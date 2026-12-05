#ifndef OPAL_LOCKS_IRQLOCK_H
#define OPAL_LOCKS_IRQLOCK_H

#include <stdatomic.h>

typedef struct spinlock {
    atomic_flag flag;
} spinlock_t;

typedef struct irqsave {
    bool irq_state;
} irqsave_t;

void spinlock_acquire(spinlock_t *lock);
void spinlock_release(spinlock_t *lock);

[[nodiscard]] irqsave_t irqspin_acquire(spinlock_t *lock);
void irqspin_release(spinlock_t *lock, irqsave_t *irqsave);

static inline void spinlock_init(spinlock_t *lock) {
    atomic_flag_clear(&lock->flag);
}

#define SPINLOCK_INIT { .flag = ATOMIC_FLAG_INIT }
#define DEFINE_SPINLOCK(name) spinlock_t name = SPINLOCK_INIT

#endif
