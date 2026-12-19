// Only linked into the private EGL test library.
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
int __real_os_create_anonymous_file(int64_t, const char *);
int __wrap_os_create_anonymous_file(int64_t size, const char *name) {
    if (getenv("AUDIT_FAIL_SHM")) {
        errno = ENOMEM;
        return -1;
    }
    return __real_os_create_anonymous_file(size, name);
}
