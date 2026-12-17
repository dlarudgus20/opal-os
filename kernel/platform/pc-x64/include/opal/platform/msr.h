#ifndef OPAL_PLATFORM_MSR_H
#define OPAL_PLATFORM_MSR_H

#include <stddef.h>
#include <stdint.h>

#include <opal/attributes.h>

#define IA32_APIC_BASE 0x1b

#define IA32_APIC_BASE_EXTD (1ul << 10)
#define IA32_APIC_BASE_EN   (1ul << 11)
#define IA32_APIC_BASE_ADDR (~0xfff)

ALWAYS_INLINE void asm_wrmsr(uint32_t id, uint64_t value) {
    __asm__ volatile ("wrmsr" : : "c"(id), "a"((uint32_t)value), "d"(value >> 32));
}

[[nodiscard]] ALWAYS_INLINE uint64_t asm_rdmsr(uint32_t id) {
    uint64_t value;
    __asm__ volatile ("rdmsr" : "=A"(value) : "c"(id));
    return value;
}

#endif
