#include <kc/fmt.h>

#include <opal/klog.h>

#include <opal/platform/drivers/uart.h>
#include <opal/platform/asm.h>

#define UART_REG_DATA 0
#define UART_REG_IER 1
#define UART_REG_FCR 2
#define UART_REG_LCR 3
#define UART_REG_MCR 4
#define UART_REG_LSR 5
#define UART_REG_DLL 0
#define UART_REG_DLM 1

#define UART_COM1_BASE 0x3F8

static struct klog_sink klog_sink_uart;
static struct trivia_sink trivia_sink_uart;

void hw_init(void) {
    asm_out8(UART_COM1_BASE + UART_REG_IER, 0x00); /* Disable interrupts */
    asm_out8(UART_COM1_BASE + UART_REG_LCR, 0x80); /* Enable DLAB */

    /* 115200 / 3 = 38400 baud */
    asm_out8(UART_COM1_BASE + UART_REG_DLL, 0x03);
    asm_out8(UART_COM1_BASE + UART_REG_DLM, 0x00);

    asm_out8(UART_COM1_BASE + UART_REG_LCR, 0x03); /* 8 bits, no parity, 1 stop */
    asm_out8(UART_COM1_BASE + UART_REG_FCR, 0xC7); /* Enable FIFO, clear queues */
    asm_out8(UART_COM1_BASE + UART_REG_MCR, 0x0B); /* IRQs disabled, RTS/DSR set */
}

void uart_early_init(void) {
    hw_init();
    klog_register_sink(&klog_sink_uart);
    klog_register_trivia_sink(&trivia_sink_uart);
}

static void write_byte(char ch) {
    while (!(asm_in8(UART_COM1_BASE + UART_REG_LSR) & 0x20)) {}
    asm_out8(UART_COM1_BASE + UART_REG_DATA, (uint8_t)ch);
}

static void write_char(char ch) {
    if (ch == '\n') {
        write_byte('\r');
    }
    write_byte(ch);
}

static void write_string(const char *str) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        write_char(str[i]);
    }
}

static void write_string_n(const char *bytes, size_t len) {
    for (size_t i = 0; i < len; i++) {
        write_char(bytes[i]);
    }
}

static void uart_klog_write(uint16_t level, const char *msg, uint16_t msglen) {
    const char *colors[KLOG_LEVEL_COUNT] = {
        // clang-format off
        "\033[97;101m",     // red bg & white fg for KLOG_CRITICAL
        "\033[91m",         // red for KLOG_ERROR
        "\033[93m",         // yellow for KLOG_WARNING
        "\033[96m",         // cyan for KLOG_NOTICE
        "\033[92m",         // green for KLOG_INFO
        "\033[90m",         // gray for KLOG_DEBUG
        // clang-format on
    };

    const char *color = colors[level < KLOG_LEVEL_COUNT ? level : KLOG_DEBUG];

    write_string(color);
    write_string_n(msg, msglen);
    write_string("\033[0m\n"); // reset color & newline
}

static struct klog_sink klog_sink_uart = {
    .write = uart_klog_write,
};

static struct trivia_sink trivia_sink_uart = {
    .write = write_char,
};
