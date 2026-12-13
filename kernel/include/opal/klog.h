#ifndef OPAL_KLOG_H
#define OPAL_KLOG_H

#include <stddef.h>
#include <stdint.h>

#include <kc/attributes.h>
#include <kc/kassert.h>

#include <opal/utils/linkedlist.h>

#define KLOG_MAX_MSGLEN UINT16_MAX

enum { KLOG_NORMAL, KLOG_WRAP };

enum {
    KLOG_CRITICAL,
    KLOG_ERROR,
    KLOG_WARNING,
    KLOG_NOTICE,
    KLOG_INFO,
    KLOG_DEBUG,
    KLOG_LEVEL_COUNT,
};

struct klog_record_header {
    uint32_t seq;
    uint16_t msglen;
    uint16_t level;
};

struct klog_sink {
    struct linkedlist_link link;
    void (*write)(uint16_t level, const char *msg, uint16_t msglen);
};

struct trivia_sink {
    struct linkedlist_link link;
    void (*write)(char ch);
};

void klog_init(void);

void klog_register_sink(struct klog_sink *sink);
void klog_register_trivia_sink(struct trivia_sink *sink);

void klog_write(uint16_t level, const char *msg, uint16_t msglen);
void klog_write_panic(uint16_t level, const char *msg, uint16_t msglen);

[[nodiscard]] bool klog_read(struct klog_record_header *header_out, char *msg_out, size_t msg_size);

PRINTF_ATTR(2, 3) int klog_format(uint16_t level, const char *fmt, ...);

PRINTF_ATTR(1, 2) void ktrivia(const char *fmt, ...);

#define klogf(level, fmt, ...) klog_format(level, fmt __VA_OPT__(,) __VA_ARGS__)

#define kcritical(fmt, ...) klogf(KLOG_CRITICAL, fmt __VA_OPT__(,) __VA_ARGS__)
#define kerror(fmt, ...)    klogf(KLOG_ERROR, fmt __VA_OPT__(,) __VA_ARGS__)
#define kwarn(fmt, ...)     klogf(KLOG_WARNING, fmt __VA_OPT__(,) __VA_ARGS__)
#define knotice(fmt, ...)   klogf(KLOG_NOTICE, fmt __VA_OPT__(,) __VA_ARGS__)
#define kinfo(fmt, ...)     klogf(KLOG_INFO, fmt __VA_OPT__(,) __VA_ARGS__)
#define kdebug(fmt, ...)    klogf(KLOG_DEBUG, fmt __VA_OPT__(,) __VA_ARGS__)

#endif
