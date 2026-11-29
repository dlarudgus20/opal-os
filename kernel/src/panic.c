#include <kc/kassert.h>
#include <kc/stdio.h>
#include <kc/stdlib.h>

#include <opal/klog.h>
#include <opal/test.h>

#include <opal/platform/asm.h>

[[noreturn]] void _panic_format(
    const char *fmt, const char *file, const char *func, unsigned line, ...) {
    static bool panicking = false;
    static char buffer[4096];

    interrupts_disable();

    test_mark_panicked();

    if (!panicking) {
        panicking = true;

        const int prefix_result =
            ksnprintf(buffer, sizeof(buffer), " [%s:%u %s()] ", file, line, func);
        const size_t prefix_len =
            prefix_result < 0 ? 0 : MIN((size_t)prefix_result, sizeof(buffer) - 1);
        const size_t remaining = sizeof(buffer) - prefix_len;

        va_list args;
        va_start(args, line);
        const int body_result = kvsnprintf(buffer + prefix_len, remaining, fmt, args);
        va_end(args);

        const size_t body_len = body_result < 0 ? 0 : MIN((size_t)body_result, remaining - 1);
        klog_write_panic(KLOG_CRITICAL, buffer, (uint16_t)(prefix_len + body_len));
    }

    test_abort();

    while (1) {
        wait_for_interrupt();
    }
}
