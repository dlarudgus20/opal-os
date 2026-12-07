#ifndef OPAL_PLATFORM_IRQ_ISR_H
#define OPAL_PLATFORM_IRQ_ISR_H

#include <stdint.h>

#include <opal/attributes.h>

#define ISR_STACKFRAME_PUSH \
    uint64_t gs; \
    uint64_t fs; \
    uint64_t es; \
    uint64_t ds; \
    uint64_t r15; \
    uint64_t r14; \
    uint64_t r13; \
    uint64_t r12; \
    uint64_t r11; \
    uint64_t r10; \
    uint64_t r9; \
    uint64_t r8; \
    uint64_t rsi; \
    uint64_t rdi; \
    uint64_t rdx; \
    uint64_t rcx; \
    uint64_t rbx; \
    uint64_t rax; \
    uint64_t rbp;

#define ISR_STACKFRAME_IRETQ \
    uint64_t rip; \
    uint64_t cs; \
    uint64_t rflags; \
    uint64_t rsp; \
    uint64_t ss;

struct isr_stackframe {
    ISR_STACKFRAME_PUSH
    ISR_STACKFRAME_IRETQ
};

struct isr_stackframe_ec {
    ISR_STACKFRAME_PUSH
    uint64_t error_code;
    ISR_STACKFRAME_IRETQ
};

#define PRI_ISR_STACKFRAME \
    "gs=0x%04lx fs=0x%04lx es=0x%04lx ds=0x%04lx " \
    "r15=0x%016lx r14=0x%016lx r13=0x%016lx r12=0x%016lx r11=0x%016lx r10=0x%016lx r9=0x%016lx r8=0x%016lx " \
    "rsi=0x%016lx rdi=0x%016lx rdx=0x%016lx rcx=0x%016lx rbx=0x%016lx rax=0x%016lx " \
    "rbp=0x%016lx rip=0x%016lx cs=0x%04lx rflags=%#010lx rsp=0x%016lx ss=0x%04lx"

#define ARG_ISR_STACKFRAME(frame) \
    frame->gs, frame->fs, frame->es, frame->ds, \
    frame->r15, frame->r14, frame->r13, frame->r12, frame->r11, frame->r10, frame->r9, frame->r8, \
    frame->rsi, frame->rdi, frame->rdx, frame->rcx, frame->rbx, frame->rax, \
    frame->rbp, frame->rip, frame->cs, frame->rflags, frame->rsp, frame->ss

void isr_divide_by_zero();
void isr_debug();
void isr_nmi();
void isr_breakpoint();
void isr_overflow();
void isr_bound_range_exceeded();
void isr_invalid_opcode();
void isr_device_not_available();
void isr_double_fault();
void isr_invalid_tss();
void isr_segment_not_present();
void isr_stack_segment_fault();
void isr_general_protection_fault();
void isr_page_fault();
void isr_x87_floating_point();
void isr_alignment_check();
void isr_machine_check();
void isr_simd_floating_point();
void isr_unknown();

void isr_impl_divide_by_zero(struct isr_stackframe *frame);
void isr_impl_debug(struct isr_stackframe *frame);
void isr_impl_nmi(struct isr_stackframe *frame);
void isr_impl_breakpoint(struct isr_stackframe *frame);
void isr_impl_overflow(struct isr_stackframe *frame);
void isr_impl_bound_range_exceeded(struct isr_stackframe *frame);
void isr_impl_invalid_opcode(struct isr_stackframe *frame);
void isr_impl_device_not_available(struct isr_stackframe *frame);
void isr_impl_double_fault(struct isr_stackframe_ec *frame);
void isr_impl_invalid_tss(struct isr_stackframe_ec *frame);
void isr_impl_segment_not_present(struct isr_stackframe_ec *frame);
void isr_impl_stack_segment_fault(struct isr_stackframe_ec *frame);
void isr_impl_general_protection_fault(struct isr_stackframe_ec *frame);
void isr_impl_page_fault(struct isr_stackframe_ec *frame);
void isr_impl_x87_floating_point(struct isr_stackframe *frame);
void isr_impl_alignment_check(struct isr_stackframe_ec *frame);
void isr_impl_machine_check(struct isr_stackframe *frame);
void isr_impl_simd_floating_point(struct isr_stackframe *frame);
void isr_impl_unknown(struct isr_stackframe *frame);

#endif
