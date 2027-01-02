// Test a C PDK guest that calls a custom host function in `extism:host/user`.
#define EXTISM_IMPLEMENTATION
#include <extism-pdk.h>

EXTISM_IMPORT_USER("shout")
extern uint64_t shout(uint64_t);

int32_t EXTISM_EXPORTED_FUNCTION(loud) {
  uint64_t in_len = extism_input_length();
  ExtismHandle req = extism_alloc(in_len);
  if (in_len) {
    uint8_t buf[64];
    if (in_len > sizeof(buf) || !extism_load_input(0, buf, in_len)) {
      extism_error_set_buf_from_sz("input too long");
      return 1;
    }
    extism_store_to_handle(req, 0, buf, in_len);
  }
  ExtismHandle reply = shout(req);
  uint64_t reply_len = extism_length(reply);
  uint8_t out[65];
  if (reply_len > sizeof(out) - 1 || (reply_len && !extism_load_from_handle(reply, 0, out, reply_len))) {
    extism_error_set_buf_from_sz("reply too long");
    return 1;
  }
  out[reply_len] = '!';
  extism_output_buf(out, reply_len + 1);
  return 0;
}
