bits 64

section .text

%macro push_all 0
    push rbp
    push rax
    push rbx
    push rcx
    push rdx
    push rdi
    push rsi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    xor rax, rax
    mov ax, ds
    push rax
    mov ax, es
    push rax
    push fs
    push gs
%endmacro

%macro pop_all 0
    pop gs
    pop fs
    pop rax
    mov es, ax
    pop rax
    mov ds, ax
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rsi
    pop rdi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    pop rbp
%endmacro

%macro define_isr 1
extern isr_impl_%1
global isr_%1
isr_%1:
    push_all
    cld
    mov rdi, rsp
    call isr_impl_%1
    pop_all
    iretq
%endmacro

%macro define_isr_err 1
extern isr_impl_%1
global isr_%1
isr_%1:
    push_all
    cld
    mov rdi, rsp    ; because of error code, rsp is not aligned to 16 bytes
    sub rsp, 8      ; align rsp for SysV ABI
    call isr_impl_%1
    add rsp, 8
    pop_all
    add rsp, 8
    iretq
%endmacro

define_isr     divide_by_zero
define_isr     debug
define_isr     nmi
define_isr     breakpoint
define_isr     overflow
define_isr     bound_range_exceeded
define_isr     invalid_opcode
define_isr     device_not_available
define_isr_err double_fault
define_isr_err invalid_tss
define_isr_err segment_not_present
define_isr_err stack_segment_fault
define_isr_err general_protection_fault
define_isr_err page_fault
define_isr     x87_floating_point
define_isr_err alignment_check
define_isr     machine_check
define_isr     simd_floating_point
define_isr     unknown
