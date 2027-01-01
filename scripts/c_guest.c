// Test a guest that copies input through C memory and reports an error to the host.
#define EXTISM_IMPLEMENTATION
#include <extism-pdk.h>

int32_t EXTISM_EXPORTED_FUNCTION(wrap) {
  uint8_t text[66];
  uint64_t n = extism_input_length();
  if (n > sizeof(text) - 2 || (n && !extism_load_input(0, text + 1, n))) {
    extism_error_set_buf_from_sz("cannot wrap input");
    return 1;
  }
  text[0] = '[';
  text[n + 1] = ']';
  extism_output_buf(text, n + 2);
  return 0;
}

int32_t EXTISM_EXPORTED_FUNCTION(unwrap) {
  uint64_t n = extism_input_length();
  uint8_t first, last;
  if (n < 2 || !extism_load_input(0, &first, 1) || !extism_load_input(n - 1, &last, 1) ||
      first != '[' || last != ']') {
    extism_error_set_buf_from_sz("expected brackets");
    return 1;
  }
  return extism_output_set_from_handle(extism_input_offset(), 1, n - 2) ? 0 : 1;
}
