#include <opal/test.h>

#ifndef OPAL_TEST

void test_run(void) {}
void test_mark_panicked(void) {}
void test_abort(void) {}

#else

#include <kc/kassert.h>

#include <opal/klog.h>

#include <opal/platform/asm.h>
#include <opal/platform/debug_exit.h>

extern const struct test_info *const test_start__[];
extern const struct test_info *const test_end__[];

static struct {
    bool running;
    uint32_t run_count;
    uint32_t pass_count;
    uint32_t fail_count;
    uint32_t current_failures;
    const char *current_name;
} g_test_state;

static void test_begin(const char *name) {
    g_test_state.current_name = name;
    g_test_state.current_failures = 0;
    ktrivia("test %s ... ", name);
}

static void test_end(void) {
    g_test_state.run_count++;
    if (g_test_state.current_failures == 0) {
        g_test_state.pass_count++;
        ktrivia("ok\n");
    } else {
        g_test_state.fail_count++;
        ktrivia("\n");
    }
    g_test_state.current_name = 0;
}

static void test_print_summary(void) {
    ktrivia("==== test end ====\n  run=%u pass=%u fail=%u\n", g_test_state.run_count,
        g_test_state.pass_count, g_test_state.fail_count);
}

static void test_record_failure(void) {
    g_test_state.current_failures++;
    if (g_test_state.current_failures == 1) {
        ktrivia("FAILED\n");
    } else {
        ktrivia("\n");
    }
}

void test_condition_failed(const char *check, const char *expr, const char *file, unsigned line) {
    test_record_failure();
    ktrivia("  %s:%u: %s(%s)", file, line, check, expr);
}

void test_expect_eq_u64_failed(const char *expected_expr, const char *actual_expr,
    uint64_t expected, uint64_t actual, const char *file, unsigned line) {
    test_record_failure();
    ktrivia("  %s:%u: EXPECT_EQ(%s, %s), expected=0x%llx actual=0x%llx", file, line, expected_expr,
        actual_expr, (unsigned long long)expected, (unsigned long long)actual);
}

void test_expect_streq_failed(const char *expected_expr, const char *actual_expr,
    const char *expected, const char *actual, const char *file, unsigned line) {
    test_record_failure();
    ktrivia("  %s:%u: EXPECT_STREQ(%s, %s), expected=\"%s\" actual=\"%s\"", file, line,
        expected_expr, actual_expr, expected ? expected : "(null)", actual ? actual : "(null)");
}

static void debug_exit(bool ok) {
#ifdef PLATFORM_HAS_DEBUG_EXIT
    platform_debug_exit(ok);
    while (1) {
        wait_for_interrupt();
    }
#endif
}

void test_run(void) {
    g_test_state.run_count = 0;
    g_test_state.pass_count = 0;
    g_test_state.fail_count = 0;
    g_test_state.current_failures = 0;
    g_test_state.current_name = 0;
    g_test_state.running = true;
    ktrivia("\n==== test run ====\n");

    for (const struct test_info *const *pp = test_start__; pp < test_end__; pp++) {
        if (!*pp) {
            continue;
        }
        const struct test_info *p = *pp;
        test_begin(p->item);
        p->fn();
        test_end();
    }

    test_print_summary();
    if (g_test_state.fail_count != 0) {
        debug_exit(false);
    }
    g_test_state.running = false;

    debug_exit(true);
}

void test_mark_panicked(void) {
    if (!g_test_state.running) {
        return;
    }
    test_record_failure();
}

void test_abort(void) {
    if (!g_test_state.running) {
        return;
    }
    g_test_state.running = false;

    if (g_test_state.current_name) {
        g_test_state.current_name = 0;
        g_test_state.run_count++;
        g_test_state.fail_count++;
        test_print_summary();
    }

    debug_exit(false);
}

#endif // OPAL_TEST
