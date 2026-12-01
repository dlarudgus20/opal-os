#include <opal/platform/platform.h>
#include <opal/platform/drivers/uart.h>
#include <opal/platform/boot/bootinfo.h>

void platform_init(void) {
    uart_early_init();
    bootinfo_init();
}
