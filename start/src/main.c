#include <stddef.h>

#include <kc/kassert.h>

int _start(void) {
    unreachable();
}

[[noreturn]] void _panic_format(
    const char *fmt, const char *file, const char *func, unsigned line, ...) {
    (void)fmt;
    (void)file;
    (void)func;
    (void)line;

    unreachable();
}
