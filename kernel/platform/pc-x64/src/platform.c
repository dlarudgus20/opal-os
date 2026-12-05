#include <opal/platform/platform.h>
#include <opal/platform/drivers/uart.h>
#include <opal/platform/boot/bootinfo.h>

#include "descriptors.h"

void platform_init(void) {
    descriptors_init();
    uart_early_init();
    bootinfo_init();
}
