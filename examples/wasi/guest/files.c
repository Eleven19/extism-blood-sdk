// The host gives this command at most one folder. WASI assigns it descriptor 3.
#include <stdbool.h>
#include <stddef.h>

#define WASI(name) __attribute__((import_module("wasi_snapshot_preview1"), import_name(#name)))
// Use the wasm32 type directly. The host's stdint.h can require its own C library.
typedef unsigned long long wasi_rights;
_Static_assert(sizeof(wasi_rights) == 8, "WASI rights must be 64 bits");
typedef struct { const void *data; size_t len; } buffer;
enum { DOCK = 3, CREATE = 1, EXCLUSIVE = 4, READ = 2, WRITE = 64 };

WASI(path_open) int open_at(int dir, int lookup, const char *name, size_t len, int flags,
                            wasi_rights rights, wasi_rights inherited, int fd_flags, int *fd);
WASI(fd_read) int read_file(int fd, const buffer *buffers, size_t count, size_t *used);
WASI(fd_write) int write_file(int fd, const buffer *buffers, size_t count, size_t *used);
WASI(fd_close) int close_file(int fd);

// Read one extra byte so the guest can reject a name that is too long.
int read_name(unsigned char *bytes, size_t capacity) {
    int fd;
    if (open_at(DOCK, 0, "name.txt", 8, 0, READ, 0, 0, &fd)) return -1;
    size_t total = 0;
    while (total < capacity) {
        buffer part = {bytes + total, capacity - total};
        size_t used;
        if (read_file(fd, &part, 1, &used)) {
            close_file(fd);
            return -1;
        }
        if (!used) break;
        total += used;
    }
    return close_file(fd) ? -1 : (int)total;
}

// Create a new pass. Never replace an existing file.
bool save_pass(const unsigned char *bytes, size_t len) {
    int fd;
    if (open_at(DOCK, 0, "pass.txt", 8, CREATE | EXCLUSIVE, WRITE, 0, 0, &fd)) return false;
    while (len) {
        buffer part = {bytes, len};
        size_t used;
        if (write_file(fd, &part, 1, &used) || !used) {
            close_file(fd);
            return false;
        }
        bytes += used;
        len -= used;
    }
    return close_file(fd) == 0;
}
