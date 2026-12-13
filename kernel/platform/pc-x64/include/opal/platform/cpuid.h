#ifndef OPAL_PLATFORM_CPUID_H
#define OPAL_PLATFORM_CPUID_H

#include <stddef.h>
#include <stdint.h>

#include <opal/attributes.h>

#define CPUID_LEAF_GETFEATURES  1

#define CPUID_FEAT_EDX_APIC     (1u << 9)
#define CPUID_FEAT_EDX_FXSR     (1u << 24)
#define CPUID_FEAT_EDX_SSE      (1u << 25)

struct cpuid_info {
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
};

[[nodiscard]] ALWAYS_INLINE struct cpuid_info asm_cpuid(uint32_t leaf, uint32_t subleaf) {
    struct cpuid_info info;
    __asm__ volatile ( "cpuid"
        : "=a"(info.eax), "=b"(info.ebx), "=c"(info.ecx), "=d"(info.edx)
        : "a"(leaf), "c"(subleaf));
    return info;
}

#endif
