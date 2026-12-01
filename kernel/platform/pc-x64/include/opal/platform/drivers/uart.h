#ifndef OPAL_PLATFORM_PC_X64_DRIVERS_UART_H
#define OPAL_PLATFORM_PC_X64_DRIVERS_UART_H

#include <stdarg.h>

#include <kc/attributes.h>

void uart_early_init(void);
void uart_write_char(char ch);

#endif
