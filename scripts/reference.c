/*
 * Does the same as acceptance/acceptance.blood, with libextism:
 *
 *   reference MANIFEST INPUT [--wasi] FUNCTION...
 *
 * Calls the functions on one plug-in, in this order. Prints one line for each call: "ok" and the
 * output, or "error" and the message. The plug-in can import `shout`, which returns its text in
 * capital letters.
 */
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#include <fcntl.h>
#include <io.h>
#endif
#include <extism.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void shout(ExtismCurrentPlugin *plugin, const ExtismVal *inputs, ExtismSize n_inputs, ExtismVal *outputs,
                  ExtismSize n_outputs, void *data) {
  (void)n_inputs, (void)n_outputs, (void)data;
  ExtismMemoryHandle text = (ExtismMemoryHandle)inputs[0].v.i64;
  ExtismSize length = extism_current_plugin_memory_length(plugin, text);
  ExtismMemoryHandle reply = extism_current_plugin_memory_alloc(plugin, length);
  /* The memory can move when it grows, so get its address after the allocation. */
  uint8_t *memory = extism_current_plugin_memory(plugin);
  for (ExtismSize i = 0; i < length; i++) {
    uint8_t c = memory[text + i];
    memory[reply + i] = c >= 'a' && c <= 'z' ? c - 32 : c;
  }
  outputs[0].v.i64 = (int64_t)reply;
}

static void host_reflect(ExtismCurrentPlugin *plugin, const ExtismVal *inputs, ExtismSize n_inputs,
                         ExtismVal *outputs, ExtismSize n_outputs, void *data) {
  (void)n_inputs, (void)n_outputs, (void)data;
  ExtismMemoryHandle text = (ExtismMemoryHandle)inputs[0].v.i64;
  ExtismSize length = extism_current_plugin_memory_length(plugin, text);
  ExtismMemoryHandle reply = extism_current_plugin_memory_alloc(plugin, length);
  uint8_t *memory = extism_current_plugin_memory(plugin);
  memcpy(memory + reply, memory + text, length);
  outputs[0].v.i64 = (int64_t)reply;
}

int main(int argc, char **argv) {
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  if (argc < 4) {
    fprintf(stderr, "usage: %s MANIFEST INPUT [--wasi] FUNCTION...\n", argv[0]);
    return 2;
  }
  char manifest[65536];
  FILE *file = fopen(argv[1], "rb");
  size_t length = file ? fread(manifest, 1, sizeof manifest, file) : 0;
  if (file) fclose(file);
  ExtismValType i64 = ExtismValType_I64;
  ExtismFunction *fn_shout = extism_function_new("shout", &i64, 1, &i64, 1, shout, NULL, NULL);
  ExtismFunction *fn_reflect = extism_function_new("host_reflect", &i64, 1, &i64, 1, host_reflect, NULL, NULL);
  const ExtismFunction *functions[] = {fn_shout, fn_reflect};
  char *message = NULL;
  int wasi = strcmp(argv[3], "--wasi") == 0;
  ExtismPlugin *plugin = extism_plugin_new((const uint8_t *)manifest, length, functions, 2, wasi, &message);
  if (!plugin) {
    fprintf(stderr, "cannot load the plug-in: %s\n", message);
    extism_plugin_new_error_free(message);
    return 2;
  }
  extism_plugin_allow_http_response_headers(plugin);
  for (int i = wasi ? 4 : 3; i < argc; i++) {
    if (extism_plugin_call(plugin, argv[i], (const uint8_t *)argv[2], strlen(argv[2])) == 0) {
      printf("ok %.*s\n", (int)extism_plugin_output_length(plugin), (const char *)extism_plugin_output_data(plugin));
    } else {
      const char *error = extism_plugin_error(plugin);
      printf("error %s\n", error ? error : "(no message)");
    }
  }
  extism_plugin_free(plugin);
  extism_function_free(fn_shout);
  extism_function_free(fn_reflect);
  return 0;
}
