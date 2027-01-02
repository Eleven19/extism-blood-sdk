// The connection between Blood and Wasmtime.
//
// Each plug-in has a worker thread, which runs all of its Wasm code. The thread of the caller and
// the worker take turns: exactly one of them runs. When the plug-in calls the host, the worker
// copies the arguments, gives the turn to the caller, and waits for the answer. Thus the caller
// answers with ordinary Blood code, and C never calls Blood.
//
// Only the thread that has the turn may touch a plug-in. The mutex of the turn orders all access,
// except for the separate atomic cancellation handle.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#define WASM_API_EXTERN
#define WASI_API_EXTERN
#include <process.h>
#include <windows.h>
#include <shlobj.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif
#include <errno.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wasmtime.h>

#include "kernel.h"

#define ENV "extism:host/env"
#define WORKER_STACK (16u << 20)
#define WASM_STACK (8u << 20)
#define MIN_WASM_STACK (64u << 10)
#define MAX_WASM_STACK (14u << 20)
#define MAX_PARAMS 16
#define MAX_RESULTS 16
#define MAX_TRACE_FRAMES 16
#define MAX_FRAME_NAME 256
// How long to wait before the next try to stop a plug-in that is over its time limit.
#define STOP_AGAIN_NS 10000000u
// An epoch deadline that no call reaches.
#define NO_LIMIT (1u << 30)

// What `extism_blood_start` and `extism_blood_answer` return. core/wasmtime.blood has the same list.
enum { DONE = 0, HOST_CALL = 1, TRAP = 2, TIMEOUT = 3, NO_FUNCTION = 4, BAD_SIGNATURE = 5, OUT_OF_FUEL = 6, CANCELLED = 7 };
enum { TURN_CALLER, TURN_WORKER };
enum { GO_ON, STOP_ABORT, STOP_TIMEOUT };

// The kernel functions that the shim calls itself.
enum { ALLOC, FREE, LENGTH, LENGTH_UNSAFE, INPUT_SET, OUTPUT_OFFSET, OUTPUT_LENGTH, ERROR_SET, ERROR_GET, RESET, KERNEL_FUNCTIONS };
static const struct { const char *name; int params, results; } KERNEL_NAMES[KERNEL_FUNCTIONS] = {
  {"alloc", 1, 1}, {"free", 1, 0}, {"length", 1, 1}, {"length_unsafe", 1, 1}, {"input_set", 2, 0},
  {"output_offset", 0, 1}, {"output_length", 0, 1}, {"error_set", 1, 0}, {"error_get", 0, 1}, {"reset", 0, 0},
};

typedef struct { uint8_t *data; size_t len; } bytes;
typedef struct {
  bytes module, function;
  uint32_t index;
  size_t offset;
} trace_frame;
typedef struct { const char **items; size_t count; } strings;
typedef struct {
  bytes buf;
  size_t capacity, limit;
  bool truncated;
} capture;

typedef struct plugin plugin;

// In params and results, b is a block, B a block that the host frees, and i, I, f, d are numbers.
typedef struct host_fn {
  plugin *owner;
  struct host_fn *next;
  char *module, *name;
  size_t n_params;
  char params[MAX_PARAMS];
  size_t n_results;
  char results[MAX_RESULTS];
} host_fn;

// A handle can outlive its plug-in. It never points into the store or the worker.
enum { IDLE, RUNNING, CANCELLING };
typedef struct {
  atomic_uint_fast64_t refs;
  atomic_int state;
  wasm_engine_t *engine;
} cancel_handle;

typedef struct directory {
  char *host, *guest;
  struct directory *next;
} directory;

typedef struct dependency {
  char *name;
  wasmtime_module_t *module;
  struct dependency *next;
} dependency;

struct plugin {
  uint64_t id;
  cancel_handle *handle;
  bool started, wasi, wasi_output, metered;
  strings argv, env_names, env_values;
  bytes stdin_bytes;
  bool capture_output;
  capture out, err;
  uint64_t fuel, init_fuel, consumed;
  directory *paths;
  dependency *deps;
  wasm_engine_t *engine;
  wasmtime_module_t *kernel, *module;
  wasm_exporttype_vec_t exports;
  int64_t max_instances, max_tables, max_memories;
  host_fn *functions;
  int64_t max_bytes; // for each memory, or -1

  // Each instance owns its diagnostics, even when the engine is shared.
  bool trace_traps;
  trace_frame *frames;
  size_t frame_count;
  uint64_t interval_ns, next_sample_ns;
  uint32_t sample_limit;
  atomic_uint samples;
  wasmtime_guestprofiler_t *profiler;
  wasm_byte_vec_t profile;

  // One life of the plug-in. A trap or a timeout ends it, and the next call starts a new one.
  wasmtime_store_t *store;
  wasmtime_context_t *cx;
  wasmtime_linker_t *linker;
  wasmtime_func_t kernel_fn[KERNEL_FUNCTIONS];
  wasmtime_memory_t memory;
  wasmtime_instance_t instance;
  bool has_instance, spent;

#ifdef _WIN32
  HANDLE thread;
  SRWLOCK mutex;
  CONDITION_VARIABLE changed;
#else
  pthread_t thread;
  pthread_mutex_t mutex;
  pthread_cond_t changed;
#endif
  int turn;
  bool quit;

  // The call.
  char *function;
  bytes input;
  uint64_t started_ns, elapsed_ns;
  bool has_call;
  uint64_t deadline; // in ns, or 0
  int stop;

  // The event for the caller.
  int event;
  host_fn *called;
  wasmtime_val_t raw[MAX_PARAMS];
  bytes args[MAX_PARAMS];
  int32_t code, trap;
  bytes output, error;

  // The answer of the caller.
  bytes answers[MAX_RESULTS];
  uint64_t answer_bits[MAX_RESULTS];
};

#ifdef _WIN32
static uint64_t now_ns(void) {
  LARGE_INTEGER freq, count;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&count);
  uint64_t f = (uint64_t)freq.QuadPart;
  uint64_t c = (uint64_t)count.QuadPart;
  return (c / f) * 1000000000u + ((c % f) * 1000000000u) / f;
}

static void lock_acquire(plugin *p) { AcquireSRWLockExclusive(&p->mutex); }
static void lock_release(plugin *p) { ReleaseSRWLockExclusive(&p->mutex); }
static void cond_wake(plugin *p) { WakeAllConditionVariable(&p->changed); }
static void cond_wait(plugin *p) { SleepConditionVariableSRW(&p->changed, &p->mutex, INFINITE, 0); }

static void wait_ns(plugin *p, uint64_t ns) {
  uint64_t ms = ns / 1000000u + (ns % 1000000u ? 1u : 0u);
  if (ms == 0) ms = 1;
  if (ms >= INFINITE) ms = INFINITE - 1;
  SleepConditionVariableSRW(&p->changed, &p->mutex, (DWORD)ms, 0);
}
#else
static uint64_t now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

static void lock_acquire(plugin *p) { pthread_mutex_lock(&p->mutex); }
static void lock_release(plugin *p) { pthread_mutex_unlock(&p->mutex); }
static void cond_wake(plugin *p) { pthread_cond_broadcast(&p->changed); }
static void cond_wait(plugin *p) { pthread_cond_wait(&p->changed, &p->mutex); }

static void wait_ns(plugin *p, uint64_t ns) {
#ifdef __APPLE__
  struct timespec t = {(time_t)(ns / 1000000000u), (long)(ns % 1000000000u)};
  pthread_cond_timedwait_relative_np(&p->changed, &p->mutex, &t);
#else
  uint64_t at = now_ns() + ns;
  struct timespec t = {(time_t)(at / 1000000000u), (long)(at % 1000000000u)};
  pthread_cond_timedwait(&p->changed, &p->mutex, &t);
#endif
}
#endif

static void clear(bytes *b) {
  free(b->data);
  *b = (bytes){0};
}

// Replaces `to` with a copy, which has a 0 after its end.
static bool copy(bytes *to, const void *data, size_t len) {
  clear(to);
  uint8_t *fresh = malloc(len + 1);
  if (!fresh) return false;
  if (len) memcpy(fresh, data, len);
  fresh[len] = 0;
  *to = (bytes){fresh, len};
  return true;
}

static void say(plugin *p, const char *text) { copy(&p->error, text, strlen(text)); }

static void clear_diagnostics(plugin *p) {
  for (size_t i = 0; i < p->frame_count; i++) {
    clear(&p->frames[i].module);
    clear(&p->frames[i].function);
  }
  free(p->frames);
  p->frames = NULL;
  p->frame_count = 0;
  if (p->profiler) wasmtime_guestprofiler_delete(p->profiler);
  p->profiler = NULL;
  if (p->profile.data) wasm_byte_vec_delete(&p->profile);
  p->profile = (wasm_byte_vec_t){0};
}

static void copy_name(bytes *to, const wasm_name_t *name) {
  if (name) copy(to, name->data, name->size < MAX_FRAME_NAME ? name->size : MAX_FRAME_NAME);
}

// Frame names borrow the trap or error. Copy them before releasing either object.
static void capture_trace(plugin *p, wasmtime_error_t *error, wasm_trap_t *trap) {
  if (!p->trace_traps || !p->has_call || p->frames) return;
  wasm_frame_vec_t trace;
  if (error) wasmtime_error_wasm_trace(error, &trace);
  else wasm_trap_trace(trap, &trace);
  size_t count = trace.size < MAX_TRACE_FRAMES ? trace.size : MAX_TRACE_FRAMES;
  if (count) p->frames = calloc(count, sizeof *p->frames);
  if (p->frames) {
    p->frame_count = count;
    for (size_t i = 0; i < count; i++) {
      wasm_frame_t *frame = trace.data[i];
      trace_frame *out = &p->frames[i];
      out->index = wasm_frame_func_index(frame);
      out->offset = wasm_frame_module_offset(frame);
      copy_name(&out->module, wasmtime_frame_module_name(frame));
      copy_name(&out->function, wasmtime_frame_func_name(frame));
    }
  }
  wasm_frame_vec_delete(&trace);
}

// Takes the message of `error` or `trap`, one of which is NULL, and deletes both.
static void say_why(plugin *p, wasmtime_error_t *error, wasm_trap_t *trap) {
  capture_trace(p, error, trap);
  wasm_byte_vec_t text;
  if (error) {
    wasmtime_error_message(error, &text);
    wasmtime_error_delete(error);
  } else {
    wasm_trap_message(trap, &text);
    wasmtime_trap_code_t code;
    if (wasmtime_trap_code(trap, &code)) p->trap = code;
  }
  if (trap) wasm_trap_delete(trap);
  size_t len = text.size;
  while (len && !text.data[len - 1]) len--;
  copy(&p->error, text.data, len);
  wasm_byte_vec_delete(&text);
}

// --- The memory of the plug-in ---

static bool kernel_call(plugin *p, wasmtime_context_t *cx, int which, uint64_t a, uint64_t b, uint64_t *result) {
  wasmtime_val_t args[2] = {
    {.kind = WASMTIME_I64, .of.i64 = (int64_t)a},
    {.kind = WASMTIME_I64, .of.i64 = (int64_t)b},
  };
  wasmtime_val_t value = {.kind = WASMTIME_I64};
  wasm_trap_t *trap = NULL;
  wasmtime_error_t *error = wasmtime_func_call(cx, &p->kernel_fn[which], args, KERNEL_NAMES[which].params, &value,
                                               KERNEL_NAMES[which].results, &trap);
  if (error) wasmtime_error_delete(error);
  if (trap) {
    // The time limit can stop a kernel function too. Then it is not a mistake of the plug-in.
    wasmtime_trap_code_t code;
    if (wasmtime_trap_code(trap, &code)) p->trap = code;
    wasm_trap_delete(trap);
  }
  if (error || trap) return false;
  if (result) *result = (uint64_t)value.of.i64;
  return true;
}

// Copies `len` bytes at `offset`. The numbers come from the plug-in, so they can be wrong.
static bool read_memory(plugin *p, wasmtime_context_t *cx, bytes *to, uint64_t offset, uint64_t len) {
  if (len == 0) return copy(to, NULL, 0);
  size_t size = wasmtime_memory_data_size(cx, &p->memory);
  if (offset > size || len > size - offset) return false;
  return copy(to, wasmtime_memory_data(cx, &p->memory) + offset, len);
}

// Copies a block. The offset 0 is no data, and all other offsets must be those of a block.
static bool read_block(plugin *p, wasmtime_context_t *cx, bytes *to, uint64_t offset) {
  uint64_t len = 0;
  if (offset && (!kernel_call(p, cx, LENGTH, offset, 0, &len) || !len)) return false;
  return read_memory(p, cx, to, offset, len);
}

// Makes a block. No data gives the offset 0, which is not a block.
static bool write_block(plugin *p, wasmtime_context_t *cx, bytes from, uint64_t *offset) {
  *offset = 0;
  if (!from.len) return true;
  if (!kernel_call(p, cx, ALLOC, from.len, 0, offset) || !*offset) return false;
  size_t size = wasmtime_memory_data_size(cx, &p->memory);
  if (*offset > size || from.len > size - *offset) return false;
  memcpy(wasmtime_memory_data(cx, &p->memory) + *offset, from.data, from.len);
  return true;
}

// --- Turns ---

// Gives the turn to the caller with `event`, and waits until it comes back.
static void give_to_caller(plugin *p, int event) {
  lock_acquire(p);
  p->event = event;
  p->turn = TURN_CALLER;
  cond_wake(p);
  while (p->turn != TURN_WORKER) cond_wait(p);
  lock_release(p);
}

// Gives the turn to the worker, and waits for the next event. After the time limit, it stops the
// Wasm code. It tries again until the worker answers, because the worker can be at a place where
// the first try has no effect, such as before the start of the code.
static int give_to_worker(plugin *p) {
  uint64_t deadline = p->deadline;
  uint64_t sample = p->next_sample_ns;
  lock_acquire(p);
  p->turn = TURN_WORKER;
  cond_wake(p);
  while (p->turn != TURN_CALLER) {
    if (sample && atomic_load_explicit(&p->samples, memory_order_relaxed) >= p->sample_limit) sample = 0;
    if (!deadline && !sample) {
      cond_wait(p);
      continue;
    }
    uint64_t now = now_ns();
    if (deadline && now >= deadline) {
      wasmtime_engine_increment_epoch(p->engine);
      wait_ns(p, STOP_AGAIN_NS);
    } else if (sample && now >= sample) {
      wasmtime_engine_increment_epoch(p->engine);
      sample = now + p->interval_ns;
    } else {
      uint64_t wake = !deadline || (sample && sample < deadline) ? sample : deadline;
      wait_ns(p, wake - now);
    }
  }
  int event = p->event;
  lock_release(p);
  if (event != HOST_CALL) p->elapsed_ns = now_ns() - p->started_ns;
  return event;
}

// --- The host functions, on the worker ---

static wasm_trap_t *trap_of(const char *text) { return wasmtime_trap_new(text, strlen(text)); }

static wasm_trap_t *write_results(plugin *p, wasmtime_context_t *cx, host_fn *f, wasmtime_val_t *results) {
  if (p->stop != GO_ON) return trap_of(p->stop == STOP_TIMEOUT ? "timeout" : "stopped by the host");
  for (size_t i = 0; i < f->n_results; i++) {
    uint64_t bits = p->answer_bits[i];
    switch (f->results[i]) {
      case 'b':
        if (!write_block(p, cx, p->answers[i], &bits)) return trap_of("out of memory");
        results[i] = (wasmtime_val_t){.kind = WASMTIME_I64, .of.i64 = (int64_t)bits};
        break;
      case 'I': results[i] = (wasmtime_val_t){.kind = WASMTIME_I64, .of.i64 = (int64_t)bits}; break;
      case 'i': results[i] = (wasmtime_val_t){.kind = WASMTIME_I32, .of.i32 = (int32_t)(uint32_t)bits}; break;
      case 'd': {
        results[i].kind = WASMTIME_F64;
        memcpy(&results[i].of.f64, &bits, 8);
        break;
      }
      default: {
        uint32_t low = (uint32_t)bits;
        results[i].kind = WASMTIME_F32;
        memcpy(&results[i].of.f32, &low, 4);
      }
    }
  }
  return NULL;
}

static wasm_trap_t *host_callback(void *env, wasmtime_caller_t *caller, const wasmtime_val_t *args, size_t n_args,
                                  wasmtime_val_t *results, size_t n_results) {
  host_fn *f = env;
  plugin *p = f->owner;
  wasmtime_context_t *cx = wasmtime_caller_context(caller);
  for (size_t i = 0; i < n_args; i++) {
    p->raw[i] = args[i];
    clear(&p->args[i]);
    if (f->params[i] != 'b' && f->params[i] != 'B') continue;
    if (!read_block(p, cx, &p->args[i], (uint64_t)args[i].of.i64)) return trap_of("an argument is not a block of memory");
  }
  // Two arguments can be the same block, so read all of them first.
  for (size_t i = 0; i < n_args; i++) {
    uint64_t offset = f->params[i] == 'B' ? (uint64_t)args[i].of.i64 : 0;
    if (offset && !kernel_call(p, cx, FREE, offset, 0, NULL)) return trap_of("the kernel did not free a block");
  }
  p->called = f;
  give_to_caller(p, HOST_CALL);
  wasm_trap_t *trap = write_results(p, cx, f, results);
  for (size_t i = 0; i < n_results; i++) clear(&p->answers[i]);
  return trap;
}

static wasm_valtype_t *type_of(char letter) {
  switch (letter) {
    case 'i': return wasm_valtype_new(WASM_I32);
    case 'f': return wasm_valtype_new(WASM_F32);
    case 'd': return wasm_valtype_new(WASM_F64);
    default: return wasm_valtype_new(WASM_I64);
  }
}

static wasmtime_error_t *link_function(plugin *p, host_fn *f) {
  wasm_valtype_t *types[MAX_PARAMS];
  for (size_t i = 0; i < f->n_params; i++) types[i] = type_of(f->params[i]);
  wasm_valtype_vec_t params, results;
  wasm_valtype_vec_new(&params, f->n_params, types);
  wasm_valtype_t *returns[MAX_RESULTS];
  for (size_t i = 0; i < f->n_results; i++) returns[i] = type_of(f->results[i]);
  wasm_valtype_vec_new(&results, f->n_results, returns);
  wasm_functype_t *type = wasm_functype_new(&params, &results);
  wasmtime_error_t *error = wasmtime_linker_define_func(p->linker, f->module, strlen(f->module), f->name,
                                                        strlen(f->name), type, host_callback, f, NULL);
  wasm_functype_delete(type);
  return error;
}

// --- One life of the plug-in ---

// The kernel can give the memory of a closed plug-in to a new one. On Linux, Wasmtime uses system
// calls that ThreadSanitizer does not see, so these lines tell it that the old use came first.
#if defined(__SANITIZE_THREAD__) || (defined(__has_feature) && __has_feature(thread_sanitizer))
void __tsan_acquire(void *addr);
void __tsan_release(void *addr);
static char reused;
#define MEMORY_ENDS() __tsan_release(&reused)
#define MEMORY_BEGINS() __tsan_acquire(&reused)
#else
#define MEMORY_ENDS() ((void)0)
#define MEMORY_BEGINS() ((void)0)
#endif

static void end_life(plugin *p) {
  if (p->linker) wasmtime_linker_delete(p->linker);
  MEMORY_ENDS();
  if (p->store) wasmtime_store_delete(p->store);
  p->linker = NULL;
  p->store = NULL;
  p->cx = NULL;
  p->has_instance = p->spent = false;
}

// An engine can serve several stores. An epoch tick wakes them all. Only the store
// whose call expired or was cancelled must stop.
static bool cancelled(plugin *p) { return atomic_load(&p->handle->state) == CANCELLING; }

static wasmtime_error_t *tick(wasmtime_context_t *cx, void *data, uint64_t *delta,
                              wasmtime_update_deadline_kind_t *kind) {
  (void)cx;
  plugin *p = data;
  if (cancelled(p)) return wasmtime_error_new("cancelled");
  if (p->deadline && now_ns() >= p->deadline) {
    p->stop = STOP_TIMEOUT;
    return wasmtime_error_new("timeout");
  }
  // Other instances can advance the same epoch. Sample only when this instance is due.
  if (p->profiler && p->next_sample_ns) {
    uint64_t now = now_ns();
    if (now >= p->next_sample_ns) {
      // Keep the original cadence. Skip missed intervals if a host call took a long time.
      uint64_t next = p->next_sample_ns + p->interval_ns;
      if (next <= now) next = now + p->interval_ns;
      wasmtime_guestprofiler_sample(p->profiler, p->store, 0);
      unsigned count = atomic_fetch_add_explicit(&p->samples, 1, memory_order_relaxed) + 1;
      p->next_sample_ns = count < p->sample_limit ? next : 0;
    }
  }
  *delta = 1;
  *kind = WASMTIME_UPDATE_DEADLINE_CONTINUE;
  return NULL;
}

// A write past the limit still succeeds. The caller can see which stream lost bytes.
static ptrdiff_t capture_write(void *data, const unsigned char *src, size_t size) {
  capture *s = data;
  size_t available = s->limit - s->buf.len;
  size_t n = size > available ? available : size;
  size_t needed = s->buf.len + n;
  if (needed > s->capacity) {
    size_t cap = s->capacity ? 2 * s->capacity : 256;
    if (cap < needed) cap = needed;
    if (cap > s->limit) cap = s->limit;
    uint8_t *buf = realloc(s->buf.data, cap);
    if (!buf) return -ENOMEM;
    s->buf.data = buf;
    s->capacity = cap;
  }
  if (n) memcpy(s->buf.data + s->buf.len, src, n);
  s->buf.len = needed;
  if (n < size) s->truncated = true;
  return (ptrdiff_t)size;
}

static bool link_wasi(plugin *p) {
  wasi_config_t *config = wasi_config_new();
  if ((p->argv.count && !wasi_config_set_argv(config, p->argv.count, p->argv.items)) ||
      (p->env_names.count && !wasi_config_set_env(config, p->env_names.count, p->env_names.items, p->env_values.items))) {
    wasi_config_delete(config);
    say(p, "invalid WASI arguments or environment");
    return false;
  }
  if (p->stdin_bytes.len) {
    // Wasmtime takes ownership. Keep the original for the next instance.
    wasm_byte_vec_t input;
    wasm_byte_vec_new(&input, p->stdin_bytes.len, (const char *)p->stdin_bytes.data);
    wasi_config_set_stdin_bytes(config, &input);
  }
  if (p->capture_output) {
    wasi_config_set_stdout_custom(config, capture_write, &p->out, NULL);
    wasi_config_set_stderr_custom(config, capture_write, &p->err, NULL);
  } else if (p->wasi_output) {
    wasi_config_inherit_stdout(config);
    wasi_config_inherit_stderr(config);
  }
  for (directory *d = p->paths; d; d = d->next) {
    bool ro = !strncmp(d->host, "ro:", 3);
    if (!wasi_config_preopen_dir(config, d->host + (ro ? 3 : 0), d->guest, !ro)) {
      wasi_config_delete(config);
      say(p, "cannot open a WASI directory");
      return false;
    }
  }
  wasmtime_error_t *error = wasmtime_context_set_wasi(p->cx, config);
  if (!error) error = wasmtime_linker_define_wasi(p->linker);
  if (!error) return true;
  say_why(p, error, NULL);
  return false;
}

static bool set_fuel(plugin *p, uint64_t fuel) {
  if (!p->metered) return true;
  wasmtime_error_t *error = wasmtime_context_set_fuel(p->cx, fuel);
  if (!error) return true;
  say_why(p, error, NULL);
  return false;
}

// Makes a store with the kernel and the host functions. The plug-in itself comes at its first call.
static bool begin_life(plugin *p) {
  end_life(p);
  p->store = wasmtime_store_new(p->engine, NULL, NULL);
  p->cx = wasmtime_store_context(p->store);
  // An element of a table needs about 8 bytes.
  int64_t elements = p->max_bytes < 0 ? -1 : p->max_bytes / 8;
  wasmtime_store_limiter(p->store, p->max_bytes, elements, p->max_instances, p->max_tables, p->max_memories);
  wasmtime_context_set_epoch_deadline(p->cx, NO_LIMIT);
  wasmtime_store_epoch_deadline_callback(p->store, tick, p, NULL);
  p->linker = wasmtime_linker_new(p->engine);
  if (!set_fuel(p, UINT64_MAX) || (p->wasi && !link_wasi(p))) {
    end_life(p);
    return false;
  }
  wasmtime_error_t *error = wasmtime_linker_module(p->linker, p->cx, ENV, strlen(ENV), p->kernel);
  for (host_fn *f = p->functions; f && !error; f = f->next) error = link_function(p, f);
  if (error) {
    say_why(p, error, NULL);
    end_life(p);
    return false;
  }
  wasmtime_extern_t item;
  bool found = true;
  for (int i = 0; i < KERNEL_FUNCTIONS && found; i++) {
    const char *name = KERNEL_NAMES[i].name;
    found = wasmtime_linker_get(p->linker, p->cx, ENV, strlen(ENV), name, strlen(name), &item) &&
            item.kind == WASMTIME_EXTERN_FUNC;
    if (found) p->kernel_fn[i] = item.of.func;
  }
  found = found && wasmtime_linker_get(p->linker, p->cx, ENV, strlen(ENV), "memory", 6, &item) &&
          item.kind == WASMTIME_EXTERN_MEMORY;
  if (!found) {
    say(p, "the kernel of Extism is not complete");
    end_life(p);
    return false;
  }
  p->memory = item.of.memory;
  MEMORY_BEGINS();
  return true;
}

// The module owns the exported function types for the life of this handle.
static const wasm_functype_t *exported(plugin *p, const char *name, size_t len) {
  for (size_t i = 0; i < p->exports.size; i++) {
    const wasm_exporttype_t *item = p->exports.data[i];
    const wasm_name_t *key = wasm_exporttype_name(item);
    if (key->size == len && (!len || !memcmp(key->data, name, len)))
      return wasm_externtype_as_functype_const(wasm_exporttype_type(item));
  }
  return NULL;
}

static bool takes_nothing(const wasm_functype_t *type) { return wasm_functype_params(type)->size == 0; }

// Calls an export that takes nothing. `result` is NULL if it gives nothing.
static bool call_export(plugin *p, const char *name, wasmtime_val_t *result, bool entry_point) {
  wasmtime_extern_t item;
  if (!wasmtime_instance_export_get(p->cx, &p->instance, name, strlen(name), &item)) {
    say(p, "the plug-in lost a function");
    return false;
  }
  wasm_trap_t *trap = NULL;
  wasmtime_error_t *error = wasmtime_func_call(p->cx, &item.of.func, NULL, 0, result, result ? 1 : 0, &trap);
  if (!error && !trap) return true;
  int status;
  if (error && p->wasi && entry_point && wasmtime_error_exit_status(error, &status)) {
    wasmtime_error_delete(error);
    p->spent = true;
    p->code = status;
    return true;
  }
  say_why(p, error, trap);
  return false;
}

static bool begin_instance(plugin *p) {
  wasm_trap_t *trap = NULL;
  // Linked reactors can run start functions. They need the worker, call limits and host callbacks too.
  for (dependency *d = p->deps; d; d = d->next) {
    wasmtime_error_t *err = wasmtime_linker_module(p->linker, p->cx, d->name, strlen(d->name), d->module);
    if (err) {
      if (p->metered) {
        uint64_t left;
        wasmtime_error_t *fuel_error = wasmtime_context_get_fuel(p->cx, &left);
        if (fuel_error) wasmtime_error_delete(fuel_error);
        else if (!left) p->trap = WASMTIME_TRAP_CODE_OUT_OF_FUEL;
      }
      say_why(p, err, NULL);
      return false;
    }
  }
  wasmtime_error_t *error = wasmtime_linker_instantiate(p->linker, p->cx, p->module, &p->instance, &trap);
  if (error || trap) {
    say_why(p, error, trap);
    return false;
  }
  p->has_instance = true;
  const wasm_functype_t *hs = exported(p, "hs_init", 7);
  if (hs) {
    const wasm_functype_t *init = exported(p, "_initialize", 11);
    bool reactor = init && takes_nothing(init) && !wasm_functype_results(init)->size;
    size_t count = wasm_functype_results(hs)->size;
    if (reactor && !call_export(p, "_initialize", NULL, false)) return false;
    wasmtime_extern_t item;
    wasmtime_instance_export_get(p->cx, &p->instance, "hs_init", 7, &item);
    wasmtime_val_t args[2] = {{.kind = WASMTIME_I32}, {.kind = WASMTIME_I32}};
    wasmtime_val_t *results = count ? calloc(count, sizeof *results) : NULL;
    if (count && !results) { say(p, "out of memory"); return false; }
    error = wasmtime_func_call(p->cx, &item.of.func, args, 2, results, count, &trap);
    if (!error && !trap) {
      for (size_t i = 0; i < count; i++) wasmtime_val_unroot(&results[i]);
    }
    free(results);
    if (!error && !trap) return true;
    say_why(p, error, trap);
    return false;
  }
  const char *names[] = {"__wasm_call_ctors", "_initialize"};
  for (int i = 0; i < 2; i++) {
    const wasm_functype_t *type = exported(p, names[i], strlen(names[i]));
    if (!type) continue;
    bool fits = takes_nothing(type) && wasm_functype_results(type)->size == 0;
    return !fits || call_export(p, names[i], NULL, false);
  }
  return true;
}

// Use Wasmtime's extended value API. wasm_valtype_kind can abort for SIMD and reference types.
static bool callable(const wasm_functype_t *type) {
  if (!takes_nothing(type)) return false;
  const wasm_valtype_vec_t *results = wasm_functype_results(type);
  if (!results->size) return true;
  if (results->size != 1) return false;
  wasmtime_valtype_t result;
  wasmtime_valtype_new(results->data[0], &result);
  bool fits = result.kind == WASMTIME_VALTYPE_KIND_I32;
  wasmtime_valtype_delete(&result);
  return fits;
}

// Reads the error that the plug-in set, if there is one.
//
// The plug-in can damage the list of blocks so that `length` has no end, and there can be no time
// limit here. `length_unsafe` does not use the list, and `read_memory` checks what it gives.
static bool read_error(plugin *p) {
  uint64_t offset = 0, len = 0;
  bytes text = {0};
  if (!kernel_call(p, p->cx, ERROR_GET, 0, 0, &offset) || !offset) return false;
  if (!kernel_call(p, p->cx, LENGTH_UNSAFE, offset, 0, &len) || !read_memory(p, p->cx, &text, offset, len) || !len) {
    clear(&text);
    return false;
  }
  clear(&p->error);
  p->error = text;
  return true;
}

// Ends a call that did not come to its end.
static int broken(plugin *p) {
  p->spent = true;
  if (cancelled(p)) return CANCELLED;
  if (p->trap == WASMTIME_TRAP_CODE_OUT_OF_FUEL) return OUT_OF_FUEL;
  if (p->stop == STOP_TIMEOUT || p->trap == WASMTIME_TRAP_CODE_INTERRUPT) return TIMEOUT;
  // The error that the plug-in set says more than the trap. The limit is far away, because the
  // epoch can be over the old one.
  wasmtime_context_set_epoch_deadline(p->cx, NO_LIMIT);
  read_error(p);
  return TRAP;
}

// Wasmtime copies the names and module references. Include all linked guest modules and the kernel.
static bool start_profile(plugin *p) {
  size_t n = 2;
  for (dependency *d = p->deps; d; d = d->next) n++;
  wasmtime_guestprofiler_modules_t *modules = calloc(n, sizeof *modules);
  wasm_name_t *names = calloc(n, sizeof *names);
  if (!modules || !names) {
    free(modules);
    free(names);
    say(p, "cannot allocate profile module list");
    return false;
  }
  names[0] = (wasm_name_t){.size = 4, .data = "main"};
  names[1] = (wasm_name_t){.size = strlen(ENV), .data = ENV};
  modules[0] = (wasmtime_guestprofiler_modules_t){&names[0], p->module};
  modules[1] = (wasmtime_guestprofiler_modules_t){&names[1], p->kernel};
  size_t i = 2;
  for (dependency *d = p->deps; d; d = d->next, i++) {
    names[i] = (wasm_name_t){.size = strlen(d->name), .data = d->name};
    modules[i] = (wasmtime_guestprofiler_modules_t){&names[i], d->module};
  }
  wasm_name_t name = {.size = strlen(p->function), .data = p->function};
  p->profiler = wasmtime_guestprofiler_new(p->engine, &name, p->interval_ns, modules, n);
  free(modules);
  free(names);
  return true;
}

static int run(plugin *p) {
  const wasm_functype_t *type = exported(p, p->function, strlen(p->function));
  if (!type) return NO_FUNCTION;
  if (!callable(type)) return BAD_SIGNATURE;
  bool has_code = wasm_functype_results(type)->size == 1;

  if ((p->spent || !p->store) && !begin_life(p)) return TRAP;
  if (p->interval_ns && !start_profile(p)) return TRAP;
  wasmtime_context_set_epoch_deadline(p->cx, 1);
  if (cancelled(p)) return broken(p);
  // The constructors come first, so that they do not change the error and the output of the call.
  if (!p->has_instance && (!set_fuel(p, p->init_fuel) || !begin_instance(p))) return broken(p);
  if (!set_fuel(p, p->fuel)) return broken(p);
  uint64_t input = 0;
  if (!kernel_call(p, p->cx, ERROR_SET, 0, 0, NULL) || !kernel_call(p, p->cx, RESET, 0, 0, NULL) ||
      !write_block(p, p->cx, p->input, &input) || !kernel_call(p, p->cx, INPUT_SET, input, p->input.len, NULL)) {
    if (p->trap == WASMTIME_TRAP_CODE_OUT_OF_FUEL) p->consumed = p->fuel;
    say(p, "out of memory for the input");
    return broken(p);
  }
  wasmtime_val_t code = {.kind = WASMTIME_I32};
  bool ok = call_export(p, p->function, has_code ? &code : NULL, true);
  if (p->metered) {
    uint64_t left = 0;
    wasmtime_error_t *error = wasmtime_context_get_fuel(p->cx, &left);
    if (error) wasmtime_error_delete(error);
    else p->consumed = p->fuel - left;
    // Reading the result uses trusted kernel calls. Do not charge those to the guest.
    if (!set_fuel(p, UINT64_MAX)) return broken(p);
  }
  if (!ok) return broken(p);
  if (has_code && !p->spent) p->code = code.of.i32;
  if (!strcmp(p->function, "_start")) p->spent = true; // A command runs one time.
  // The time can end between the last instruction and here. The call is complete, so use it.
  wasmtime_context_set_epoch_deadline(p->cx, NO_LIMIT);
  if (read_error(p)) return DONE;
  uint64_t offset = 0, len = 0;
  if (!kernel_call(p, p->cx, OUTPUT_OFFSET, 0, 0, &offset) || !kernel_call(p, p->cx, OUTPUT_LENGTH, 0, 0, &len) ||
      !read_memory(p, p->cx, &p->output, offset, len)) {
    say(p, "the output is not in the memory of the plug-in");
    p->spent = true;
    return TRAP;
  }
  return DONE;
}

static void *work(void *env) {
  plugin *p = env;
  lock_acquire(p);
  while (p->turn != TURN_WORKER) cond_wait(p);
  lock_release(p);
  while (!p->quit) {
    int event = run(p);
    if (atomic_exchange(&p->handle->state, IDLE) == CANCELLING) {
      p->spent = true;
      event = CANCELLED;
    }
    give_to_caller(p, event);
  }
  return NULL;
}

// --- The functions for Blood, on the thread of the caller ---

void extism_blood_close(plugin *p);

static char *text_of(const uint8_t *data, size_t len) {
  bytes b = {0};
  return copy(&b, data, len) ? (char *)b.data : NULL;
}

bool extism_blood_define(plugin *p, const uint8_t *module, size_t module_len, const uint8_t *name, size_t name_len,
                         const uint8_t *params, size_t n_params, const uint8_t *results, size_t n_results) {
  if (n_params > MAX_PARAMS || n_results > MAX_RESULTS) return false;
  host_fn *f = calloc(1, sizeof *f);
  if (!f) return false;
  *f = (host_fn){.owner = p, .next = p->functions, .n_params = n_params, .n_results = n_results};
  f->module = text_of(module, module_len);
  f->name = text_of(name, name_len);
  if (n_params) memcpy(f->params, params, n_params);
  if (n_results) memcpy(f->results, results, n_results);
  p->functions = f;
  return f->module && f->name;
}

// The functions of `extism:host/env` that the kernel does not have.
static const struct { const char *name, *params, *results; } HOST_NAMES[] = {
  {"config_get", "B", "b"}, {"var_get", "B", "b"}, {"var_set", "BB", ""},
  {"http_request", "BB", "b"}, {"http_status_code", "", "i"}, {"http_headers", "", "b"},
  {"log_trace", "B", ""}, {"log_debug", "B", ""}, {"log_info", "B", ""}, {"log_warn", "B", ""}, {"log_error", "B", ""},
  {"get_log_level", "", "i"},
};

#ifdef _WIN32
static unsigned __stdcall work_win(void *env) {
  work(env);
  return 0;
}

static bool begin_thread(plugin *p) {
  InitializeSRWLock(&p->mutex);
  InitializeConditionVariable(&p->changed);
  uintptr_t handle = _beginthreadex(NULL, WORKER_STACK, work_win, p, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
  if (!handle) return false;
  p->thread = (HANDLE)handle;
  return true;
}

static void end_thread(plugin *p) {
  WaitForSingleObject(p->thread, INFINITE);
  CloseHandle(p->thread);
}
#else
static bool begin_thread(plugin *p) {
  pthread_condattr_t clock;
  pthread_condattr_init(&clock);
#ifndef __APPLE__
  pthread_condattr_setclock(&clock, CLOCK_MONOTONIC);
#endif
  pthread_mutex_init(&p->mutex, NULL);
  pthread_cond_init(&p->changed, &clock);
  pthread_condattr_destroy(&clock);
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  bool ok = !pthread_attr_setstacksize(&attributes, WORKER_STACK) && !pthread_create(&p->thread, &attributes, work, p);
  pthread_attr_destroy(&attributes);
  if (!ok) {
    pthread_mutex_destroy(&p->mutex);
    pthread_cond_destroy(&p->changed);
  }
  return ok;
}

static void end_thread(plugin *p) {
  pthread_join(p->thread, NULL);
  pthread_mutex_destroy(&p->mutex);
  pthread_cond_destroy(&p->changed);
}
#endif

// A compiled plug-in owns only immutable code and settings. It needs no worker.
plugin *extism_blood_new(int64_t max_pages, bool metered, uint64_t fuel, uint64_t init_fuel, bool wasi, bool output) {
  plugin *p = calloc(1, sizeof *p);
  if (!p) return NULL;
  p->max_bytes = max_pages < 0 ? -1 : max_pages * 65536;
  p->metered = metered;
  p->fuel = fuel;
  p->init_fuel = init_fuel;
  p->wasi = wasi;
  p->wasi_output = output;
  return p;
}

void extism_blood_store_limits(plugin *p, int64_t instances, int64_t tables, int64_t memories) {
  p->max_instances = instances;
  p->max_tables = tables;
  p->max_memories = memories;
}

// The C API reads cache settings from a file. Each opener creates its own file in
// the trusted cache directory. Never overwrite a host file or another opener's settings.
static bool directory_cache(plugin *p, wasm_config_t *config, const char *dir, const uint8_t *settings, size_t len) {
  size_t capacity = strlen(dir) + 64;
  char *file = malloc(capacity);
  if (!file) { say(p, "cannot allocate cache path"); return false; }
  bool written = false;
  wasmtime_error_t *error = NULL;
#ifdef _WIN32
  wchar_t *wide = malloc(capacity * sizeof *wide);
  if (!wide || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, dir, -1, wide, (int)capacity)) goto failed;
  for (wchar_t *c = wide; *c; c++) if (*c == L'/') *c = L'\\';
  int rc = SHCreateDirectoryExW(NULL, wide, NULL);
  if (rc != ERROR_SUCCESS && rc != ERROR_ALREADY_EXISTS && rc != ERROR_FILE_EXISTS) goto failed;
  static atomic_uint_fast64_t sequence;
  HANDLE handle = INVALID_HANDLE_VALUE;
  for (int i = 0; i < 64; i++) {
    uint64_t id = atomic_fetch_add_explicit(&sequence, 1, memory_order_relaxed);
    snprintf(file, capacity, "%s\\.extism-%lu-%llu.toml", dir, GetCurrentProcessId(), (unsigned long long)id);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, file, -1, wide, (int)capacity)) goto failed;
    handle = CreateFileW(wide, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (handle != INVALID_HANDLE_VALUE) break;
    if (GetLastError() != ERROR_FILE_EXISTS) goto failed;
  }
  if (handle == INVALID_HANDLE_VALUE) goto failed;
  DWORD count = 0;
  written = WriteFile(handle, settings, (DWORD)len, &count, NULL) && count == len;
  if (!CloseHandle(handle)) written = false;
  if (written) error = wasmtime_config_cache_config_load(config, file);
  if (!DeleteFileW(wide)) written = false;
failed:
  free(wide);
#else
  strcpy(file, dir);
  for (char *c = file + 1; ; c++) {
    if (*c && *c != '/') continue;
    char saved = *c;
    *c = 0;
    struct stat st;
    if (stat(file, &st) == 0) {
      if (!S_ISDIR(st.st_mode)) goto failed;
    } else if (errno != ENOENT || (mkdir(file, 0700) && errno != EEXIST)) goto failed;
    if (!saved) break;
    *c = saved;
  }
  strcat(file, "/.extism-XXXXXX");
  int fd = mkstemp(file);
  if (fd < 0) goto failed;
  size_t offset = 0;
  while (offset < len) {
    ssize_t n = write(fd, settings + offset, len - offset);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    offset += (size_t)n;
  }
  written = close(fd) == 0 && offset == len;
  if (written) error = wasmtime_config_cache_config_load(config, file);
  if (unlink(file)) written = false;
failed:
#endif
  free(file);
  if (error) { say_why(p, error, NULL); return false; }
  if (!written) { say(p, "cannot prepare settings in the Wasmtime cache directory"); return false; }
  return true;
}

// Keep the plug-in handle on failure so the caller can read Wasmtime's error before closing it.
bool extism_blood_configure(plugin *p, bool cache, const uint8_t *path, size_t len,
                            const uint8_t *settings, size_t settings_len, uint8_t level, bool parallel,
                            bool debug_info, bool trace, uint32_t interval_ms, uint32_t limit,
                            uint64_t stack_bytes) {
  if (stack_bytes && (stack_bytes < MIN_WASM_STACK || stack_bytes > MAX_WASM_STACK)) {
    say(p, "max_wasm_stack_bytes out of range");
    return false;
  }
  size_t wasm_stack = stack_bytes ? (size_t)stack_bytes : WASM_STACK;
  p->trace_traps = trace;
  p->interval_ns = (uint64_t)interval_ms * 1000000u;
  p->sample_limit = limit;
  wasm_config_t *config = wasm_config_new();
  wasmtime_config_debug_info_set(config, debug_info);
  wasmtime_config_epoch_interruption_set(config, true);
  wasmtime_config_consume_fuel_set(config, p->metered);
  wasmtime_config_max_wasm_stack_set(config, wasm_stack);
  wasmtime_config_async_stack_size_set(config, wasm_stack + (1u << 20));
  wasmtime_config_cranelift_opt_level_set(config, level);
  wasmtime_config_parallel_compilation_set(config, parallel);
  if (cache) {
    char *file = len ? text_of(path, len) : NULL;
    if (len && !file) {
      wasm_config_delete(config);
      say(p, "cannot copy cache configuration path");
      return false;
    }
    bool ok = true;
    if (settings_len) {
      ok = directory_cache(p, config, file, settings, settings_len);
    } else {
      wasmtime_error_t *error = wasmtime_config_cache_config_load(config, file);
      if (error) { say_why(p, error, NULL); ok = false; }
    }
    free(file);
    if (!ok) { wasm_config_delete(config); return false; }
  }
  p->engine = wasm_engine_new_with_config(config);
  if (!p->engine) { say(p, "cannot create Wasmtime engine"); return false; }
  wasmtime_error_t *error = wasmtime_module_new(p->engine, KERNEL, sizeof KERNEL, &p->kernel);
  if (error) { say_why(p, error, NULL); return false; }
  return true;
}

static bool append_string(strings *s, const uint8_t *data, size_t len) {
  if (len && memchr(data, 0, len)) return false;
  const char **items = realloc(s->items, (s->count + 1) * sizeof *items);
  if (!items) return false;
  s->items = items;
  items[s->count] = text_of(data, len);
  if (!items[s->count]) return false;
  s->count++;
  return true;
}

static void free_strings(strings s) {
  for (size_t i = 0; i < s.count; i++) free((void *)s.items[i]);
  free(s.items);
}

static bool copy_strings(strings *dest, strings src) {
  for (size_t i = 0; i < src.count; i++) {
    if (!append_string(dest, (const uint8_t *)src.items[i], strlen(src.items[i]))) return false;
  }
  return true;
}

bool extism_blood_wasi_arg(plugin *p, const uint8_t *arg, size_t len) {
  return append_string(&p->argv, arg, len);
}

bool extism_blood_wasi_env(plugin *p, const uint8_t *key, size_t n, const uint8_t *value, size_t len) {
  return n && !memchr(key, '=', n) && append_string(&p->env_names, key, n) && append_string(&p->env_values, value, len);
}

bool extism_blood_wasi_io(plugin *p, const uint8_t *input, size_t len, bool enabled, uint32_t limit) {
  p->capture_output = enabled;
  p->out.limit = p->err.limit = limit;
  return !len || copy(&p->stdin_bytes, input, len);
}

bool extism_blood_preopen(plugin *p, const uint8_t *host, size_t hn, const uint8_t *guest, size_t gn) {
  if (!hn || !gn || memchr(host, 0, hn) || memchr(guest, 0, gn) || (hn == 3 && !memcmp(host, "ro:", 3))) return false;
  directory **tail = &p->paths;
  while (*tail) {
    if (strlen((*tail)->guest) == gn && !memcmp((*tail)->guest, guest, gn)) return false;
    tail = &(*tail)->next;
  }
  directory *d = calloc(1, sizeof *d);
  if (!d) return false;
  *tail = d;
  d->host = text_of(host, hn);
  d->guest = text_of(guest, gn);
  return d->host && d->guest;
}

static dependency *find_module(dependency *list, const char *name, size_t len) {
  for (dependency *d = list; d; d = d->next) {
    if (strlen(d->name) == len && !memcmp(d->name, name, len)) return d;
  }
  return NULL;
}

// Order dependencies without recursion. No guest code can run during compilation.
static bool order_modules(plugin *p) {
  dependency **next = &p->deps;
  while (*next) {
    dependency **pick = next;
    for (; *pick; pick = &(*pick)->next) {
      wasm_importtype_vec_t imports;
      wasmtime_module_imports((*pick)->module, &imports);
      bool ready = true;
      for (size_t i = 0; i < imports.size && ready; i++) {
        const wasm_name_t *name = wasm_importtype_module(imports.data[i]);
        ready = !find_module(*next, name->data, name->size);
      }
      wasm_importtype_vec_delete(&imports);
      if (ready) break;
    }
    if (!*pick) { say(p, "cycle in the module imports"); return false; }
    dependency *d = *pick;
    *pick = d->next;
    d->next = *next;
    *next = d;
    next = &d->next;
  }
  return true;
}

static bool add_dependency(plugin *p, const char *name, size_t len, wasmtime_module_t *module) {
  if (memchr(name, 0, len) || find_module(p->deps, name, len)) {
    say(p, "invalid or duplicate module name");
    return false;
  }
  dependency *d = calloc(1, sizeof *d);
  if (!d) return false;
  d->name = text_of((const uint8_t *)name, len);
  if (!d->name) { free(d); return false; }
  d->module = module;
  d->next = p->deps;
  p->deps = d;
  return true;
}

plugin *extism_blood_duplicate(plugin *source) {
  plugin *p = calloc(1, sizeof *p);
  if (!p) return NULL;
  p->engine = wasmtime_engine_clone(source->engine);
  p->trace_traps = source->trace_traps;
  p->interval_ns = source->interval_ns;
  p->sample_limit = source->sample_limit;
  p->kernel = wasmtime_module_clone(source->kernel);
  p->module = wasmtime_module_clone(source->module);
  wasmtime_module_exports(p->module, &p->exports);
  p->max_bytes = source->max_bytes;
  extism_blood_store_limits(p, source->max_instances, source->max_tables, source->max_memories);
  p->metered = source->metered;
  p->fuel = source->fuel;
  p->init_fuel = source->init_fuel;
  p->wasi = source->wasi;
  p->wasi_output = source->wasi_output;
  if (!copy_strings(&p->argv, source->argv) || !copy_strings(&p->env_names, source->env_names) ||
      !copy_strings(&p->env_values, source->env_values) ||
      !extism_blood_wasi_io(p, source->stdin_bytes.data, source->stdin_bytes.len,
                            source->capture_output, (uint32_t)source->out.limit)) goto fail;
  for (directory *d = source->paths; d; d = d->next) {
    if (!extism_blood_preopen(p, (const uint8_t *)d->host, strlen(d->host), (const uint8_t *)d->guest, strlen(d->guest))) goto fail;
  }
  for (dependency *d = source->deps; d; d = d->next) {
    wasmtime_module_t *cloned = wasmtime_module_clone(d->module);
    if (!add_dependency(p, d->name, strlen(d->name), cloned)) {
      wasmtime_module_delete(cloned);
      goto fail;
    }
  }
  // add_dependency prepends. Restore the source's checked order without inspecting imports again.
  dependency *list = p->deps;
  p->deps = NULL;
  while (list) {
    dependency *d = list;
    list = list->next;
    d->next = p->deps;
    p->deps = d;
  }
  return p;
fail:
  extism_blood_close(p);
  return NULL;
}

// A temporary linker checks function types without executing any start functions.
static wasm_trap_t *placeholder(void *env, wasmtime_caller_t *caller, const wasmtime_val_t *args, size_t n,
                                wasmtime_val_t *results, size_t count) {
  (void)env; (void)caller; (void)args; (void)n; (void)results; (void)count;
  return trap_of("link check only");
}

static bool declare_exports(plugin *p, wasmtime_linker_t *check, dependency *d) {
  wasm_exporttype_vec_t exports;
  wasmtime_module_exports(d->module, &exports);
  wasmtime_error_t *error = NULL;
  for (size_t i = 0; i < exports.size && !error; i++) {
    const wasm_name_t *name = wasm_exporttype_name(exports.data[i]);
    const wasm_functype_t *type = wasm_externtype_as_functype_const(wasm_exporttype_type(exports.data[i]));
    if (type) error = wasmtime_linker_define_func(check, d->name, strlen(d->name), name->data, name->size,
                                                  type, placeholder, NULL, NULL);
  }
  wasm_exporttype_vec_delete(&exports);
  if (!error) return true;
  say_why(p, error, NULL);
  return false;
}

// Only the name and kind of a linked resource can be checked without an instance.
static bool resource_declared(dependency *dep, const wasm_importtype_t *item) {
  const wasm_name_t *name = wasm_importtype_name(item);
  wasm_exporttype_vec_t exports;
  wasmtime_module_exports(dep->module, &exports);
  bool found = false;
  for (size_t i = 0; i < exports.size; i++) {
    const wasm_name_t *other = wasm_exporttype_name(exports.data[i]);
    if (name->size == other->size && !memcmp(name->data, other->data, name->size)) {
      found = wasm_externtype_kind(wasm_importtype_type(item)) == wasm_externtype_kind(wasm_exporttype_type(exports.data[i]));
      break;
    }
  }
  wasm_exporttype_vec_delete(&exports);
  return found;
}

static bool imports_fit(plugin *p, wasmtime_linker_t *check, wasmtime_module_t *target) {
  wasm_importtype_vec_t all;
  wasmtime_module_imports(target, &all);
  bool fit = true, needs_instance = false;
  for (size_t i = 0; i < all.size && fit; i++) {
    const wasm_name_t *module = wasm_importtype_module(all.data[i]);
    const wasm_name_t *name = wasm_importtype_name(all.data[i]);
    dependency *dep = find_module(p->deps, module->data, module->size);
    bool is_function = wasm_externtype_as_functype_const(wasm_importtype_type(all.data[i])) != NULL;
    if (dep && !is_function) {
      // Memories, globals and tables need actual instances for Wasmtime to check their types.
      needs_instance = true;
      fit = resource_declared(dep, all.data[i]);
      if (!fit) say(p, "missing export in linked module");
      continue;
    }
    wasmtime_extern_t item;
    bool known = wasmtime_linker_get(check, p->cx, module->data, module->size, name->data, name->size, &item);
    // The kernel exports its memory, but it is not for the plug-in.
    fit = known && is_function;
    if (fit) continue;
    char text[512];
    snprintf(text, sizeof text, known ? "the plug-in needs `%.*s` of `%.*s` with a different type"
                                      : "the plug-in needs the function `%.*s` of `%.*s`",
             (int)(name->size < 200 ? name->size : 200), name->data,
             (int)(module->size < 200 ? module->size : 200), module->data);
    say(p, text);
  }
  wasm_importtype_vec_delete(&all);
  if (!fit || needs_instance) return fit;
  wasmtime_instance_pre_t *ready = NULL;
  wasmtime_error_t *error = wasmtime_linker_instantiate_pre(check, target, &ready);
  if (error) {
    say_why(p, error, NULL);
    bytes why = p->error;
    p->error = (bytes){0};
    char text[512];
    snprintf(text, sizeof text, "the plug-in needs a function with a different type: %.400s", why.data ? (char *)why.data : "");
    clear(&why);
    say(p, text);
    return false;
  }
  wasmtime_instance_pre_delete(ready);
  return true;
}

// Compiles the module, in the binary or the text format. If it fails, `extism_blood_text(p, 1)` says why.
bool extism_blood_compile(plugin *p, const uint8_t *name, size_t n, const uint8_t *wasm, size_t len) {
  wasmtime_module_t *module = NULL;
  wasm_byte_vec_t binary = {0};
  bool is_binary = len >= 4 && !memcmp(wasm, "\0asm", 4);
  wasmtime_error_t *error = is_binary ? NULL : wasmtime_wat2wasm((const char *)wasm, len, &binary);
  if (!error) {
    error = wasmtime_module_new(p->engine, is_binary ? wasm : (const uint8_t *)binary.data,
                                is_binary ? len : binary.size, &module);
    if (!is_binary) wasm_byte_vec_delete(&binary);
  }
  if (error) {
    say_why(p, error, NULL);
    return false;
  }
  if (n) {
    if (add_dependency(p, (const char *)name, n, module)) return true;
    wasmtime_module_delete(module);
    return false;
  }
  p->module = module;
  wasmtime_module_exports(module, &p->exports);
  return order_modules(p);
}

static bool define_env(plugin *p) {
  for (size_t i = 0; i < sizeof HOST_NAMES / sizeof *HOST_NAMES; i++) {
    if (!extism_blood_define(p, (const uint8_t *)ENV, strlen(ENV), (const uint8_t *)HOST_NAMES[i].name,
                             strlen(HOST_NAMES[i].name), (const uint8_t *)HOST_NAMES[i].params,
                             strlen(HOST_NAMES[i].params), (const uint8_t *)HOST_NAMES[i].results,
                             strlen(HOST_NAMES[i].results))) return false;
  }
  return true;
}

// Only called on a private copy. Supply declarations, without running guest
// start functions, granting access to paths, allocating guest memory or starting a worker.
bool extism_blood_prepare_check(plugin *p) {
  if (!define_env(p)) return false;
  p->store = wasmtime_store_new(p->engine, NULL, NULL);
  p->cx = wasmtime_store_context(p->store);
  p->linker = wasmtime_linker_new(p->engine);
  wasmtime_error_t *error = NULL;
  if (p->wasi) {
    error = wasmtime_context_set_wasi(p->cx, wasi_config_new());
    if (!error) error = wasmtime_linker_define_wasi(p->linker);
  }
  for (host_fn *f = p->functions; f && !error; f = f->next) error = link_function(p, f);
  if (error) { say_why(p, error, NULL); return false; }
  dependency kernel = {.name = ENV, .module = p->kernel};
  if (!declare_exports(p, p->linker, &kernel)) return false;
  for (dependency *d = p->deps; d; d = d->next)
    if (!declare_exports(p, p->linker, d)) return false;
  return true;
}

bool extism_blood_load(plugin *p) {
  static atomic_uint_fast64_t next_id = 1;
  atomic_init(&p->samples, 0);
  p->id = atomic_fetch_add_explicit(&next_id, 1, memory_order_relaxed);
  p->handle = calloc(1, sizeof *p->handle);
  if (!p->handle) { say(p, "out of memory"); return false; }
  atomic_init(&p->handle->refs, 1);
  atomic_init(&p->handle->state, IDLE);
  p->handle->engine = wasmtime_engine_clone(p->engine);
  if (!define_env(p) || !begin_life(p)) return false;
  wasmtime_linker_t *check = p->deps ? wasmtime_linker_clone(p->linker) : p->linker;
  bool ok = true;
  for (dependency *d = p->deps; d && ok; d = d->next) {
    ok = imports_fit(p, check, d->module) && declare_exports(p, check, d);
  }
  if (ok) ok = imports_fit(p, check, p->module);
  if (p->deps) wasmtime_linker_delete(check);
  if (!ok) return false;
  p->started = begin_thread(p);
  if (!p->started) say(p, "cannot start worker");
  return p->started;
}

cancel_handle *extism_blood_handle(plugin *p) {
  atomic_fetch_add(&p->handle->refs, 1);
  return p->handle;
}

bool extism_blood_cancel(cancel_handle *handle) {
  int running = RUNNING;
  if (!atomic_compare_exchange_strong(&handle->state, &running, CANCELLING)) return false;
  wasmtime_engine_increment_epoch(handle->engine);
  return true;
}

void extism_blood_release(cancel_handle *handle) {
  if (atomic_fetch_sub(&handle->refs, 1) != 1) return;
  wasm_engine_delete(handle->engine);
  free(handle);
}

uint64_t extism_blood_consumed(plugin *p) {
  return p->consumed;
}

bool extism_blood_has(plugin *p, const uint8_t *name, size_t len, bool require_callable) {
  const wasm_functype_t *type = exported(p, (const char *)name, len);
  return type && (!require_callable || ((!len || !memchr(name, 0, len)) && callable(type)));
}

uint64_t extism_blood_export_count(plugin *p) { return p->exports.size; }

bool extism_blood_export_info(plugin *p, uint64_t i, uint64_t *params, uint64_t *results, bool *can_call) {
  if (i >= p->exports.size) return false;
  const wasm_exporttype_t *item = p->exports.data[i];
  const wasm_functype_t *type = wasm_externtype_as_functype_const(wasm_exporttype_type(item));
  if (!type) return false;
  const wasm_name_t *name = wasm_exporttype_name(item);
  *params = wasm_functype_params(type)->size;
  *results = wasm_functype_results(type)->size;
  *can_call = (!name->size || !memchr(name->data, 0, name->size)) && callable(type);
  return true;
}

uint64_t extism_blood_id(plugin *p) { return p->id; }
bool extism_blood_has_wasi(plugin *p) { return p->wasi; }

// Only inspect memory on request, while the worker waits between calls.
// UINT64_MAX distinguishes a missing export from a memory with zero pages.
bool extism_blood_stats(plugin *p, uint64_t *elapsed_ns, uint64_t *memory_bytes) {
  if (!p->has_call) return false;
  *elapsed_ns = p->elapsed_ns;
  *memory_bytes = UINT64_MAX;
  wasmtime_extern_t item;
  if (p->has_instance && wasmtime_instance_export_get(p->cx, &p->instance, "memory", 6, &item)) {
    if (item.kind == WASMTIME_EXTERN_MEMORY) *memory_bytes = wasmtime_memory_data_size(p->cx, &item.of.memory);
    wasmtime_extern_delete(&item);
  }
  return true;
}

bool extism_blood_truncated(plugin *p, bool error_stream) {
  return error_stream ? p->err.truncated : p->out.truncated;
}

static void clear_result(plugin *p) {
  clear_diagnostics(p);
  atomic_store_explicit(&p->samples, 0, memory_order_relaxed);
  p->has_call = false;
  p->elapsed_ns = 0;
  p->out.buf.len = p->err.buf.len = 0;
  p->out.truncated = p->err.truncated = false;
  clear(&p->output);
  clear(&p->error);
  p->consumed = 0;
  p->code = 0;
  p->trap = -1;
  p->stop = GO_ON;
  p->deadline = 0;
}

void extism_blood_reset(plugin *p) {
  end_life(p);
  clear_result(p);
  clear(&p->out.buf);
  p->out.capacity = 0;
  clear(&p->err.buf);
  p->err.capacity = 0;
}

int32_t extism_blood_start(plugin *p, const uint8_t *name, size_t name_len, const uint8_t *input, size_t input_len,
                           uint64_t timeout_ms) {
  clear_result(p);
  p->has_call = true;
  p->started_ns = now_ns();
  p->next_sample_ns = p->interval_ns ? p->started_ns + p->interval_ns : 0;
  if (timeout_ms) {
    uint64_t now = p->started_ns;
    p->deadline = timeout_ms > (UINT64_MAX - now) / 1000000u ? 0 : now + timeout_ms * 1000000u;
  }
  free(p->function);
  p->function = text_of(name, name_len);
  // A name with a 0 in it would become a different name.
  if (p->function && strlen(p->function) != name_len) {
    p->elapsed_ns = now_ns() - p->started_ns;
    return p->event = NO_FUNCTION;
  }
  if (!p->function || !copy(&p->input, input, input_len)) {
    say(p, "out of memory");
    p->elapsed_ns = now_ns() - p->started_ns;
    return p->event = TRAP;
  }
  atomic_store(&p->handle->state, RUNNING);
  int event = give_to_worker(p);
  if (event != HOST_CALL) clear(&p->input);
  return event;
}

static int32_t go_on(plugin *p) {
  if (p->event != HOST_CALL) return p->event;
  if (cancelled(p)) p->stop = STOP_ABORT;
  if (p->stop == GO_ON && p->deadline && now_ns() >= p->deadline) p->stop = STOP_TIMEOUT;
  return give_to_worker(p);
}

// Copy all results while the worker is stopped. Resume only after the last result.
void extism_blood_set_result(plugin *p, uint64_t i, const uint8_t *data, size_t len, uint64_t bits) {
  if (i >= p->called->n_results) { p->stop = STOP_ABORT; return; }
  p->answer_bits[i] = bits;
  if (p->called->results[i] == 'b' && !copy(&p->answers[i], data, len)) p->stop = STOP_ABORT;
}

int32_t extism_blood_resume(plugin *p) { return go_on(p); }

// Built-in functions have at most one result.
int32_t extism_blood_answer(plugin *p, const uint8_t *data, size_t len) {
  if (p->called->n_results) extism_blood_set_result(p, 0, data, len, 0);
  return go_on(p);
}

int32_t extism_blood_answer_number(plugin *p, uint64_t bits) {
  extism_blood_set_result(p, 0, NULL, 0, bits);
  return go_on(p);
}

// Copies `from` if it fits, and returns its length.
static uint64_t give(const void *from, size_t len, uint8_t *out, size_t cap) {
  if (len && cap >= len) memcpy(out, from, len);
  return len;
}

uint64_t extism_blood_export_name(plugin *p, uint64_t i, uint8_t *out, size_t cap) {
  if (i >= p->exports.size) return 0;
  const wasm_name_t *name = wasm_exporttype_name(p->exports.data[i]);
  return give(name->data, name->size, out, cap);
}

// Each scan owns one module's imports at a time. The module names belong to p.
typedef struct {
  plugin *p;
  dependency *next;
  const char *source;
  wasm_importtype_vec_t imports;
  size_t index;
  const wasm_functype_t *required;
  wasm_functype_t *provided;
} import_scan;

import_scan *extism_blood_imports(plugin *p) {
  import_scan *scan = calloc(1, sizeof *scan);
  if (!scan) return NULL;
  scan->p = p;
  scan->next = p->deps;
  return scan;
}

void extism_blood_imports_close(import_scan *s) {
  if (s->provided) wasm_functype_delete(s->provided);
  wasm_importtype_vec_delete(&s->imports);
  free(s);
}

// When checking, resolve each function separately so one error does not hide the others.
bool extism_blood_import_next(import_scan *s, bool check, bool *function, bool *found) {
  if (s->provided) wasm_functype_delete(s->provided);
  s->provided = NULL;
  while (s->index == s->imports.size) {
    if (s->source && !strcmp(s->source, "main")) return false;
    wasm_importtype_vec_delete(&s->imports);
    dependency *d = s->next;
    s->source = d ? d->name : "main";
    wasmtime_module_imports(d ? d->module : s->p->module, &s->imports);
    if (d) s->next = d->next;
    s->index = 0;
  }
  const wasm_importtype_t *item = s->imports.data[s->index++];
  s->required = wasm_externtype_as_functype_const(wasm_importtype_type(item));
  *function = s->required != NULL;
  *found = false;
  if (!check) return true;
  const wasm_name_t *module = wasm_importtype_module(item), *name = wasm_importtype_name(item);
  plugin *p = s->p;
  if (!s->required) {
    dependency *d = find_module(p->deps, module->data, module->size);
    *found = d && resource_declared(d, item);
    return true;
  }
  wasmtime_extern_t value;
  if (wasmtime_linker_get(p->linker, p->cx, module->data, module->size, name->data, name->size, &value)) {
    if (value.kind == WASMTIME_EXTERN_FUNC) s->provided = wasmtime_func_type(p->cx, &value.of.func);
    wasmtime_extern_delete(&value);
    *found = s->provided != NULL;
  }
  return true;
}

// The private field numbers and type codes are read by inspection.blood.
uint64_t extism_blood_import_field(import_scan *s, uint32_t field, uint8_t *out, size_t cap) {
  const wasm_importtype_t *item = s->imports.data[s->index - 1];
  if (!field) return give(s->source, strlen(s->source), out, cap);
  if (field <= 2) {
    const wasm_name_t *text = field == 1 ? wasm_importtype_module(item) : wasm_importtype_name(item);
    return give(text->data, text->size, out, cap);
  }
  const wasm_functype_t *type = field < 5 ? s->required : s->provided;
  if (!type) return 0;
  const wasm_valtype_vec_t *types = field % 2 ? wasm_functype_params(type) : wasm_functype_results(type);
  if (cap >= types->size) for (size_t i = 0; i < types->size; i++) {
    wasmtime_valtype_t ty;
    wasmtime_valtype_new(types->data[i], &ty);
    uint8_t kind = ty.kind;
    if (kind == WASMTIME_VALTYPE_KIND_REF && ty.reftype.nullable) {
      if (ty.reftype.heaptype.kind == WASMTIME_HEAPTYPE_KIND_FUNC) kind = 6;
      if (ty.reftype.heaptype.kind == WASMTIME_HEAPTYPE_KIND_EXTERN) kind = 7;
    }
    out[i] = kind;
    wasmtime_valtype_delete(&ty);
  }
  return types->size;
}

// Serialize only on request, after the worker has returned. Repeated reads use the same bytes.
bool extism_blood_profile(plugin *p, uint32_t *samples, bool *at_limit) {
  if (p->profiler) {
    wasmtime_error_t *error = wasmtime_guestprofiler_finish(p->profiler, &p->profile);
    p->profiler = NULL;
    if (error) { wasmtime_error_delete(error); return false; }
  }
  if (!p->profile.data) return false;
  *samples = atomic_load_explicit(&p->samples, memory_order_relaxed);
  *at_limit = *samples >= p->sample_limit;
  return true;
}

bool extism_blood_frame(plugin *p, uint64_t i, uint32_t *index, uint64_t *offset) {
  if (i >= p->frame_count) return false;
  *index = p->frames[i].index;
  *offset = p->frames[i].offset;
  return true;
}

uint64_t extism_blood_frame_name(plugin *p, uint64_t i, bool module, uint8_t *out, size_t cap) {
  if (i >= p->frame_count) return 0;
  bytes name = module ? p->frames[i].module : p->frames[i].function;
  return give(name.data, name.len, out, cap);
}

uint64_t extism_blood_text(plugin *p, uint32_t which, uint8_t *out, size_t cap) {
  switch (which) {
    case 0: return give(p->output.data, p->output.len, out, cap);
    case 1: return give(p->error.data, p->error.len, out, cap);
    case 2: return p->called ? give(p->called->name, strlen(p->called->name), out, cap) : 0;
    case 3: return p->called ? give(p->called->module, strlen(p->called->module), out, cap) : 0;
    case 4: return give(p->out.buf.data, p->out.buf.len, out, cap);
    case 5: return give(p->err.buf.data, p->err.buf.len, out, cap);
    case 6: return give(p->profile.data, p->profile.size, out, cap);
    default: return 0;
  }
}

uint64_t extism_blood_arg(plugin *p, uint64_t i, uint8_t *out, size_t cap) {
  return i < MAX_PARAMS ? give(p->args[i].data, p->args[i].len, out, cap) : 0;
}

uint64_t extism_blood_arg_number(plugin *p, uint64_t i) {
  if (i >= MAX_PARAMS) return 0;
  uint32_t low;
  uint64_t bits;
  switch (p->raw[i].kind) {
    case WASMTIME_I32: return (uint32_t)p->raw[i].of.i32;
    case WASMTIME_F32: memcpy(&low, &p->raw[i].of.f32, 4); return low;
    case WASMTIME_F64: memcpy(&bits, &p->raw[i].of.f64, 8); return bits;
    default: return (uint64_t)p->raw[i].of.i64;
  }
}

int32_t extism_blood_code(plugin *p) { return p->code; }

// The number of the trap in Wasmtime, or -1.
int32_t extism_blood_trap(plugin *p) { return p->trap; }

// The time that remains for the call, or the largest number if there is no limit.
uint64_t extism_blood_remaining_ms(plugin *p) {
  if (!p->deadline) return UINT64_MAX;
  uint64_t now = now_ns();
  return now >= p->deadline ? 0 : (p->deadline - now) / 1000000u;
}

// Unwinds a plug-in that waits for an answer. Without one, it does nothing.
void extism_blood_abort(plugin *p) {
  while (p->event == HOST_CALL) {
    p->stop = STOP_ABORT;
    go_on(p);
  }
}

void extism_blood_close(plugin *p) {
  if (p->started) {
    extism_blood_abort(p);
    lock_acquire(p);
    p->quit = true;
    p->turn = TURN_WORKER;
    cond_wake(p);
    lock_release(p);
    end_thread(p);
  }
  if (p->handle) extism_blood_release(p->handle);
  clear_diagnostics(p);
  while (p->paths) {
    directory *d = p->paths;
    p->paths = d->next;
    free(d->host);
    free(d->guest);
    free(d);
  }
  while (p->deps) {
    dependency *d = p->deps;
    p->deps = d->next;
    wasmtime_module_delete(d->module);
    free(d->name);
    free(d);
  }
  end_life(p);
  free_strings(p->argv);
  free_strings(p->env_names);
  free_strings(p->env_values);
  clear(&p->stdin_bytes);
  clear(&p->out.buf);
  clear(&p->err.buf);
  if (p->module) {
    wasm_exporttype_vec_delete(&p->exports);
    wasmtime_module_delete(p->module);
  }
  if (p->kernel) wasmtime_module_delete(p->kernel);
  if (p->engine) wasm_engine_delete(p->engine);
  while (p->functions) {
    host_fn *f = p->functions;
    p->functions = f->next;
    free(f->module);
    free(f->name);
    free(f);
  }
  for (int i = 0; i < MAX_PARAMS; i++) clear(&p->args[i]);
  for (int i = 0; i < MAX_RESULTS; i++) clear(&p->answers[i]);
  clear(&p->input);
  clear(&p->output);
  clear(&p->error);
  free(p->function);
  free(p);
}
