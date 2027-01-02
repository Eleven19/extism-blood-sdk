// Test a C PDK guest covering input/output slices, config, variables and errors.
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

int32_t EXTISM_EXPORTED_FUNCTION(count_calls) {
  static const char key[] = "c_count";
  uint32_t total = 0;
  ExtismHandle prev = extism_var_get_buf(key, sizeof(key) - 1);
  if (prev) {
    uint8_t raw[4];
    if (extism_length(prev) == 4 && extism_load_from_handle(prev, 0, raw, 4)) {
      total = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) | ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 24);
    }
    extism_free(prev);
  }
  total += 1;
  uint8_t next[4] = {(uint8_t)(total & 0xff), (uint8_t)((total >> 8) & 0xff),
                     (uint8_t)((total >> 16) & 0xff), (uint8_t)((total >> 24) & 0xff)};
  ExtismHandle next_handle = extism_alloc(4);
  extism_store_to_handle(next_handle, 0, next, 4);
  extism_var_set_buf(key, sizeof(key) - 1, next_handle);

  uint8_t prefix[32];
  uint64_t prefix_len = 0;
  static const char cfg_key[] = "prefix";
  ExtismHandle cfg = extism_config_get_buf(cfg_key, sizeof(cfg_key) - 1);
  if (cfg) {
    uint64_t n = extism_length(cfg);
    if (n > sizeof(prefix)) n = sizeof(prefix);
    if (n && extism_load_from_handle(cfg, 0, prefix, n)) prefix_len = n;
    extism_free(cfg);
  }

  uint8_t out[48];
  uint64_t pos = 0;
  for (uint64_t i = 0; i < prefix_len; i++) out[pos++] = prefix[i];
  if (total >= 10) out[pos++] = (uint8_t)('0' + (total / 10) % 10);
  out[pos++] = (uint8_t)('0' + (total % 10));
  extism_output_buf(out, pos);
  return 0;
}
