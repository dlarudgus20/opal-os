#include <opal/locks/spinlock.h>

#include <opal/platform/asm.h>

void spinlock_acquire(spinlock_t *lock) {
    while (atomic_flag_test_and_set_explicit(&lock->flag, memory_order_acquire)) {
        pause();
    }
}

void spinlock_release(spinlock_t *lock) {
    atomic_flag_clear_explicit(&lock->flag, memory_order_release);
}

irqsave_t irqspin_acquire(spinlock_t *lock) {
    bool irq_state = interrupt_is_enabled();
    interrupts_disable();
    spinlock_acquire(lock);
    return (irqsave_t){ .irq_state = irq_state };
}

void irqspin_release(spinlock_t *lock, const irqsave_t *irqsave) {
    spinlock_release(lock);
    if (irqsave->irq_state) {
        interrupts_enable();
    }
}
