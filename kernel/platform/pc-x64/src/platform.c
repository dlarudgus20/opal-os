#include <opal/boot/bootinfo.h>

#include <opal/platform/platform.h>
#include <opal/platform/drivers/apic.h>
#include <opal/platform/drivers/acpi.h>
#include <opal/platform/drivers/uart.h>

#include "descriptors.h"

void platform_early_init(void) {
    descriptors_init();
    uart_early_init();
    bootinfo_init();
}

void platform_init(void) {
    acpi_init();
    apic_init();
}
