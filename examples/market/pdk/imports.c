/*
 * The functions that a rental plug-in imports from the marketplace.
 *
 * An Extism plug-in must import them from the module "extism:host/user". Blood cannot name the module of an import, so
 * each function has one HOST_FN line here. Blood calls the function `host_NAME`. Extism passes text as the offset of a
 * block, in a uint64_t. A plug-in that does not use a function does not import it.
 */
#include <stdint.h>

#ifdef __wasm__
#define HOST_FN(name)                                                      \
  __attribute__((import_module("extism:host/user"), import_name(#name)))   \
  uint64_t import_##name(uint64_t input);                                  \
  uint64_t host_##name(uint64_t input) { return import_##name(input); }
#else
/* There is no host in a native test. The test provides another layer. */
#define HOST_FN(name) \
  uint64_t host_##name(uint64_t input) { (void)input; __builtin_trap(); }
#endif

HOST_FN(hold)
HOST_FN(charge)
