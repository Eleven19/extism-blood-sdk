// The connection between Blood and Wasmtime.
//
// Each plug-in has a worker thread, which runs all of its Wasm code. The thread of the caller and
// the worker take turns: exactly one of them runs. When the plug-in calls the host, the worker
// copies the arguments, gives the turn to the caller, and waits for the answer. Thus the caller
// answers with ordinary Blood code, and C never calls Blood.
//
// Only the thread that has the turn may touch a plug-in. The mutex of the turn orders all access,
// so nothing else needs a lock.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#define WASM_API_EXTERN
#define WASI_API_EXTERN
#include <process.h>
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wasmtime.h>

#include "kernel.h"

#define ENV "extism:host/env"
#define WORKER_STACK (16u << 20)
#define WASM_STACK (8u << 20)
#define MAX_PARAMS 16
// How long to wait before the next try to stop a plug-in that is over its time limit.
#define STOP_AGAIN_NS 10000000u
// An epoch deadline that no call reaches.
#define NO_LIMIT (1u << 30)

// What `extism_blood_start` and `extism_blood_answer` return. core/wasmtime.blood has the same list.
enum { DONE = 0, HOST_CALL = 1, TRAP = 2, TIMEOUT = 3, NO_FUNCTION = 4, BAD_SIGNATURE = 5 };
enum { TURN_CALLER, TURN_WORKER };
enum { GO_ON, STOP_ABORT, STOP_TIMEOUT };

// The kernel functions that the shim calls itself.
enum { ALLOC, FREE, LENGTH, LENGTH_UNSAFE, INPUT_SET, OUTPUT_OFFSET, OUTPUT_LENGTH, ERROR_SET, ERROR_GET, RESET, KERNEL_FUNCTIONS };
static const struct { const char *name; int params, results; } KERNEL_NAMES[KERNEL_FUNCTIONS] = {
  {"alloc", 1, 1}, {"free", 1, 0}, {"length", 1, 1}, {"length_unsafe", 1, 1}, {"input_set", 2, 0},
  {"output_offset", 0, 1}, {"output_length", 0, 1}, {"error_set", 1, 0}, {"error_get", 0, 1}, {"reset", 0, 0},
};

typedef struct { uint8_t *data; size_t len; } bytes;

typedef struct plugin plugin;

// A function that Blood answers. In `params` and `result`, `b` is a block, `B` a block that the host
// frees, and `i`, `I`, `f`, `d` are numbers. A `result` of 0 is no result.
typedef struct host_fn {
  plugin *owner;
  struct host_fn *next;
  char *module, *name;
  size_t n_params;
  char params[MAX_PARAMS];
  char result;
} host_fn;

// An export of the module that has one result, and whether that is an `i32`.
typedef struct checked {
  struct checked *next;
  bool gives_i32;
  char name[];
} checked;

struct plugin {
  wasm_engine_t *engine;
  wasmtime_module_t *kernel, *module, *checker;
  checked *results;
  host_fn *functions;
  int64_t max_bytes; // for each memory, or -1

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
  bytes answer;
  uint64_t answer_bits;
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

// Takes the message of `error` or `trap`, one of which is NULL, and deletes both.
static void say_why(plugin *p, wasmtime_error_t *error, wasm_trap_t *trap) {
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
    if (wasmtime_trap_code(trap, &code) && code == WASMTIME_TRAP_CODE_INTERRUPT) p->trap = code;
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
  lock_acquire(p);
  p->turn = TURN_WORKER;
  cond_wake(p);
  while (p->turn != TURN_CALLER) {
    if (!deadline) {
      cond_wait(p);
      continue;
    }
    uint64_t now = now_ns();
    if (now < deadline) {
      wait_ns(p, deadline - now);
    } else {
      wasmtime_engine_increment_epoch(p->engine);
      wait_ns(p, STOP_AGAIN_NS);
    }
  }
  int event = p->event;
  lock_release(p);
  return event;
}

// --- The host functions, on the worker ---

static wasm_trap_t *trap_of(const char *text) { return wasmtime_trap_new(text, strlen(text)); }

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
  if (p->stop != GO_ON) return trap_of(p->stop == STOP_TIMEOUT ? "timeout" : "stopped by the host");
  if (!n_results) return NULL;
  uint64_t bits = p->answer_bits;
  switch (f->result) {
    case 'b':
      if (!write_block(p, cx, p->answer, &bits)) return trap_of("out of memory");
      results[0] = (wasmtime_val_t){.kind = WASMTIME_I64, .of.i64 = (int64_t)bits};
      break;
    case 'I': results[0] = (wasmtime_val_t){.kind = WASMTIME_I64, .of.i64 = (int64_t)bits}; break;
    case 'i': results[0] = (wasmtime_val_t){.kind = WASMTIME_I32, .of.i32 = (int32_t)(uint32_t)bits}; break;
    case 'd': {
      results[0].kind = WASMTIME_F64;
      memcpy(&results[0].of.f64, &bits, 8);
      break;
    }
    default: {
      uint32_t low = (uint32_t)bits;
      results[0].kind = WASMTIME_F32;
      memcpy(&results[0].of.f32, &low, 4);
    }
  }
  return NULL;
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
  if (f->result) {
    wasm_valtype_t *type = type_of(f->result);
    wasm_valtype_vec_new(&results, 1, &type);
  } else {
    wasm_valtype_vec_new_empty(&results);
  }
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

// Makes a store with the kernel and the host functions. The plug-in itself comes at its first call.
static bool begin_life(plugin *p) {
  end_life(p);
  p->store = wasmtime_store_new(p->engine, NULL, NULL);
  p->cx = wasmtime_store_context(p->store);
  // An element of a table needs about 8 bytes.
  if (p->max_bytes >= 0) wasmtime_store_limiter(p->store, p->max_bytes, p->max_bytes / 8, -1, -1, -1);
  wasmtime_context_set_epoch_deadline(p->cx, NO_LIMIT);
  p->linker = wasmtime_linker_new(p->engine);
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

// The type of the function `name` that the module exports, or NULL. The caller deletes it.
static wasm_functype_t *exported(plugin *p, const char *name, size_t len) {
  wasm_exporttype_vec_t all;
  wasmtime_module_exports(p->module, &all);
  wasm_functype_t *found = NULL;
  for (size_t i = 0; i < all.size && !found; i++) {
    const wasm_name_t *item = wasm_exporttype_name(all.data[i]);
    if (item->size != len || memcmp(item->data, name, len)) continue;
    const wasm_functype_t *type = wasm_externtype_as_functype_const(wasm_exporttype_type(all.data[i]));
    if (type) found = wasm_functype_copy(type);
  }
  wasm_exporttype_vec_delete(&all);
  return found;
}

static bool takes_nothing(const wasm_functype_t *type) { return wasm_functype_params(type)->size == 0; }

// Calls an export that takes nothing. `result` is NULL if it gives nothing.
static bool call_export(plugin *p, const char *name, wasmtime_val_t *result) {
  wasmtime_extern_t item;
  if (!wasmtime_instance_export_get(p->cx, &p->instance, name, strlen(name), &item)) {
    say(p, "the plug-in lost a function");
    return false;
  }
  wasm_trap_t *trap = NULL;
  wasmtime_error_t *error = wasmtime_func_call(p->cx, &item.of.func, NULL, 0, result, result ? 1 : 0, &trap);
  if (!error && !trap) return true;
  say_why(p, error, trap);
  return false;
}

static bool begin_instance(plugin *p) {
  wasm_trap_t *trap = NULL;
  wasmtime_error_t *error = wasmtime_linker_instantiate(p->linker, p->cx, p->module, &p->instance, &trap);
  if (error || trap) {
    say_why(p, error, trap);
    return false;
  }
  p->has_instance = true;
  const char *names[] = {"__wasm_call_ctors", "_initialize"};
  for (int i = 0; i < 2; i++) {
    wasm_functype_t *type = exported(p, names[i], strlen(names[i]));
    if (!type) continue;
    bool fits = takes_nothing(type) && wasm_functype_results(type)->size == 0;
    wasm_functype_delete(type);
    return !fits || call_export(p, names[i], NULL);
  }
  return true;
}

// (module (import "" "" (func (result i32))))
static const uint8_t CHECKER[] = {0, 'a', 's', 'm', 1, 0, 0, 0, 1, 5, 1, 0x60, 0, 1, 0x7f, 2, 5, 1, 0, 0, 0, 0};

// Whether the only result of the export `name` is an `i32`. `wasm_valtype_kind` aborts the program
// for types such as `v128`. Thus a small module imports the function with the type that it must have.
static bool gives_i32(plugin *p, const char *name) {
  for (checked *c = p->results; c; c = c->next) {
    if (!strcmp(c->name, name)) return c->gives_i32;
  }
  wasmtime_error_t *error = NULL;
  wasmtime_extern_t item;
  wasmtime_instance_t instance;
  wasm_trap_t *trap = NULL;
  if (!p->checker) error = wasmtime_module_new(p->engine, CHECKER, sizeof CHECKER, &p->checker);
  if (!error && wasmtime_instance_export_get(p->cx, &p->instance, name, strlen(name), &item)) {
    error = wasmtime_instance_new(p->cx, p->checker, &item, 1, &instance, &trap);
  }
  bool fits = !error && !trap;
  if (error) wasmtime_error_delete(error);
  if (trap) wasm_trap_delete(trap);
  checked *c = malloc(sizeof *c + strlen(name) + 1);
  if (c) {
    c->next = p->results;
    c->gives_i32 = fits;
    strcpy(c->name, name);
    p->results = c;
  }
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
  if (p->stop == STOP_TIMEOUT || p->trap == WASMTIME_TRAP_CODE_INTERRUPT) return TIMEOUT;
  // The error that the plug-in set says more than the trap. The limit is far away, because the
  // epoch can be over the old one.
  wasmtime_context_set_epoch_deadline(p->cx, NO_LIMIT);
  read_error(p);
  return TRAP;
}

static int run(plugin *p) {
  wasm_functype_t *type = exported(p, p->function, strlen(p->function));
  if (!type) return NO_FUNCTION;
  const wasm_valtype_vec_t *results = wasm_functype_results(type);
  bool has_code = results->size == 1;
  bool fits = takes_nothing(type) && results->size <= 1;
  wasm_functype_delete(type);
  if (!fits) return BAD_SIGNATURE;

  if ((p->spent || !p->store) && !begin_life(p)) return TRAP;
  wasmtime_context_set_epoch_deadline(p->cx, 1);
  // The constructors come first, so that they do not change the error and the output of the call.
  if (!p->has_instance && !begin_instance(p)) return broken(p);
  if (has_code && !gives_i32(p, p->function)) return BAD_SIGNATURE;
  uint64_t input = 0;
  if (!kernel_call(p, p->cx, ERROR_SET, 0, 0, NULL) || !kernel_call(p, p->cx, RESET, 0, 0, NULL) ||
      !write_block(p, p->cx, p->input, &input) || !kernel_call(p, p->cx, INPUT_SET, input, p->input.len, NULL)) {
    say(p, "out of memory for the input");
    return broken(p);
  }
  wasmtime_val_t code = {.kind = WASMTIME_I32};
  if (!call_export(p, p->function, has_code ? &code : NULL)) return broken(p);
  if (!strcmp(p->function, "_start")) p->spent = true; // A command runs one time.

  p->code = has_code ? code.of.i32 : 0;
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
                         const uint8_t *params, size_t n_params, uint8_t result) {
  if (n_params > MAX_PARAMS) return false;
  host_fn *f = calloc(1, sizeof *f);
  if (!f) return false;
  *f = (host_fn){.owner = p, .next = p->functions, .n_params = n_params, .result = (char)result};
  f->module = text_of(module, module_len);
  f->name = text_of(name, name_len);
  if (n_params) memcpy(f->params, params, n_params);
  p->functions = f;
  return f->module && f->name;
}

// The functions of `extism:host/env` that the kernel does not have.
static const struct { const char *name, *params; char result; } HOST_NAMES[] = {
  {"config_get", "B", 'b'}, {"var_get", "B", 'b'}, {"var_set", "BB", 0},
  {"http_request", "BB", 'b'}, {"http_status_code", "", 'i'}, {"http_headers", "", 'b'},
  {"log_trace", "B", 0}, {"log_debug", "B", 0}, {"log_info", "B", 0}, {"log_warn", "B", 0}, {"log_error", "B", 0},
  {"get_log_level", "", 'i'},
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

// Makes a plug-in without a module. `max_pages` is the limit of each memory, or -1.
plugin *extism_blood_new(int64_t max_pages) {
  plugin *p = calloc(1, sizeof *p);
  if (!p) return NULL;
  if (!begin_thread(p)) {
    free(p);
    return NULL;
  }
  p->max_bytes = max_pages < 0 ? -1 : max_pages * 65536;
  wasm_config_t *config = wasm_config_new();
  wasmtime_config_epoch_interruption_set(config, true);
  wasmtime_config_max_wasm_stack_set(config, WASM_STACK);
  wasmtime_config_async_stack_size_set(config, WASM_STACK + (1u << 20));
  p->engine = wasm_engine_new_with_config(config);
  wasmtime_error_t *error = wasmtime_module_new(p->engine, KERNEL, sizeof KERNEL, &p->kernel);
  if (error) wasmtime_error_delete(error);
  bool ok = !error;
  for (size_t i = 0; ok && i < sizeof HOST_NAMES / sizeof *HOST_NAMES; i++) {
    ok = extism_blood_define(p, (const uint8_t *)ENV, strlen(ENV), (const uint8_t *)HOST_NAMES[i].name,
                             strlen(HOST_NAMES[i].name), (const uint8_t *)HOST_NAMES[i].params,
                             strlen(HOST_NAMES[i].params), (uint8_t)HOST_NAMES[i].result);
  }
  if (ok) return p;
  extism_blood_close(p);
  return NULL;
}

// Whether the linker has all imports, with the right types. It does not run the module.
static bool imports_fit(plugin *p) {
  wasm_importtype_vec_t all;
  wasmtime_module_imports(p->module, &all);
  bool fit = true;
  for (size_t i = 0; i < all.size && fit; i++) {
    const wasm_name_t *module = wasm_importtype_module(all.data[i]);
    const wasm_name_t *name = wasm_importtype_name(all.data[i]);
    bool is_function = wasm_externtype_as_functype_const(wasm_importtype_type(all.data[i])) != NULL;
    wasmtime_extern_t item;
    bool known = wasmtime_linker_get(p->linker, p->cx, module->data, module->size, name->data, name->size, &item);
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
  if (!fit) return false;
  wasmtime_instance_pre_t *ready = NULL;
  wasmtime_error_t *error = wasmtime_linker_instantiate_pre(p->linker, p->module, &ready);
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
bool extism_blood_load(plugin *p, const uint8_t *wasm, size_t len) {
  wasm_byte_vec_t binary = {0};
  bool is_binary = len >= 4 && !memcmp(wasm, "\0asm", 4);
  wasmtime_error_t *error = is_binary ? NULL : wasmtime_wat2wasm((const char *)wasm, len, &binary);
  if (!error) {
    error = wasmtime_module_new(p->engine, is_binary ? wasm : (const uint8_t *)binary.data,
                                is_binary ? len : binary.size, &p->module);
    if (!is_binary) wasm_byte_vec_delete(&binary);
  }
  if (error) {
    say_why(p, error, NULL);
    return false;
  }
  return begin_life(p) && imports_fit(p);
}

bool extism_blood_has(plugin *p, const uint8_t *name, size_t len) {
  wasm_functype_t *type = exported(p, (const char *)name, len);
  if (type) wasm_functype_delete(type);
  return type != NULL;
}

int32_t extism_blood_start(plugin *p, const uint8_t *name, size_t name_len, const uint8_t *input, size_t input_len,
                           uint64_t timeout_ms) {
  clear(&p->output);
  clear(&p->error);
  p->code = 0;
  p->trap = -1;
  p->stop = GO_ON;
  p->deadline = 0;
  if (timeout_ms) {
    uint64_t now = now_ns();
    p->deadline = timeout_ms > (UINT64_MAX - now) / 1000000u ? 0 : now + timeout_ms * 1000000u;
  }
  free(p->function);
  p->function = text_of(name, name_len);
  // A name with a 0 in it would become a different name.
  if (p->function && strlen(p->function) != name_len) return p->event = NO_FUNCTION;
  if (!p->function || !copy(&p->input, input, input_len)) {
    say(p, "out of memory");
    return p->event = TRAP;
  }
  int event = give_to_worker(p);
  if (event != HOST_CALL) clear(&p->input);
  return event;
}

static int32_t go_on(plugin *p) {
  if (p->event != HOST_CALL) return p->event;
  if (p->stop == GO_ON && p->deadline && now_ns() >= p->deadline) p->stop = STOP_TIMEOUT;
  return give_to_worker(p);
}

// Answers a host call with a block, or with nothing if the function has no result.
int32_t extism_blood_answer(plugin *p, const uint8_t *data, size_t len) {
  if (!copy(&p->answer, data, len)) p->stop = STOP_ABORT;
  return go_on(p);
}

int32_t extism_blood_answer_number(plugin *p, uint64_t bits) {
  p->answer_bits = bits;
  return go_on(p);
}

// Copies `from` if it fits, and returns its length.
static uint64_t give(const void *from, size_t len, uint8_t *out, size_t cap) {
  if (len && cap >= len) memcpy(out, from, len);
  return len;
}

// 0 is the output, 1 the error, 2 the name of the host function, and 3 its module.
uint64_t extism_blood_text(plugin *p, uint32_t which, uint8_t *out, size_t cap) {
  switch (which) {
    case 0: return give(p->output.data, p->output.len, out, cap);
    case 1: return give(p->error.data, p->error.len, out, cap);
    case 2: return p->called ? give(p->called->name, strlen(p->called->name), out, cap) : 0;
    default: return p->called ? give(p->called->module, strlen(p->called->module), out, cap) : 0;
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
  extism_blood_abort(p);
  lock_acquire(p);
  p->quit = true;
  p->turn = TURN_WORKER;
  cond_wake(p);
  lock_release(p);
  end_thread(p);
  end_life(p);
  if (p->module) wasmtime_module_delete(p->module);
  if (p->kernel) wasmtime_module_delete(p->kernel);
  if (p->checker) wasmtime_module_delete(p->checker);
  while (p->results) {
    checked *c = p->results;
    p->results = c->next;
    free(c);
  }
  wasm_engine_delete(p->engine);
  while (p->functions) {
    host_fn *f = p->functions;
    p->functions = f->next;
    free(f->module);
    free(f->name);
    free(f);
  }
  for (int i = 0; i < MAX_PARAMS; i++) clear(&p->args[i]);
  clear(&p->input);
  clear(&p->output);
  clear(&p->error);
  clear(&p->answer);
  free(p->function);
  free(p);
}
