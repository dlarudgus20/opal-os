#ifndef OPAL_PLATFORM_MM_LAYOUT_H
#define OPAL_PLATFORM_MM_LAYOUT_H

// docs/opal/memory-map.md

#define EARLYMAP_START_PHYS     0x00200000u
#define EARLYMAP_END_PHYS       0x00a00000u

#define KERNEL_START_PHYS       0x00200000u
#define KERNEL_START_VIRT       0xffffffff80000000u
#define KSTACK_START_VIRT       0xffffffff8f000000u

#define DIRECT_MAP_START_VIRT   0xffff880000000000u
#define DIRECT_MAP_END_VIRT     0xffffc80000000000u
#define PAGES_START_VIRT        0xffffc90000000000u
#define PAGES_END_VIRT          0xffffca0000000000u
#define VMAP_START_VIRT         0xffffcb0000000000u
#define VMAP_END_VIRT           0xffffeb0000000000u

// linker script

extern char __kernel_start_lma[];
extern char __rodata_end_lma[];
extern char __data_end_lma[];
extern char __before_stack_lba[];
extern char __stack_bottom_lma[];
extern char __kernel_end_lma[];

#endif
