// mpu.c - the Memory Protection Unit: hardware-enforced memory boundaries.
//
// Until now, "unprivileged" only stopped tasks from touching the system
// registers. They could still read and write ANY RAM: kernel variables,
// other tasks' stacks. The MPU fixes that. It holds up to 8 "regions", each
// a power-of-two sized, size-aligned block of addresses with access rules.
// For unprivileged code, any access that doesn't fall in a region allowing
// it raises a fault (a HardFault on the M0+). Privileged code (the kernel)
// keeps the normal, unrestricted memory map (PRIVDEFENA).
//
// Our layout for user tasks:
//   region 0  flash, 16 MB at 0x10000000   read-only, executable  (code, constants)
//   region 1  .user_data, 1 KB             read/write, never executable
//   region 2  the running task's own stack read/write, never executable
//             (re-programmed on every context switch)
//
// So a user task can run its code, use its stack, and share a small data
// area with other user tasks, and nothing else. The kernel's data, the
// other tasks' stacks, the page frames and swap are all off limits.
//
// The rp2040js emulator does not implement the MPU, so there this code
// detects "no MPU" and the system relies on the software checks
// (pointer validation in system calls, stack red zones).
#include "kernel/mpu.h"
#include "arch/cm0.h"
#include "hal/rp2040.h"

#define MPU_TYPE  0xe000ed90u
#define MPU_CTRL  0xe000ed94u
#define MPU_RBAR  0xe000ed9cu   // region base address (+ VALID + region number)
#define MPU_RASR  0xe000eda0u   // region attributes and size

#define MPU_CTRL_ENABLE     (1u << 0)
#define MPU_CTRL_PRIVDEFENA (1u << 2)   // privileged code: default memory map
#define RBAR_VALID          (1u << 4)   // "use the region number in bits 3:0"

#define RASR_ENABLE  (1u << 0)
#define RASR_SIZE(log2_bytes) (((log2_bytes) - 1u) << 1)   // size = 2^(SIZE+1)
#define RASR_C       (1u << 17)          // cacheable
#define RASR_B       (1u << 16)          // bufferable
#define RASR_S       (1u << 18)          // shareable
#define RASR_AP_RW   (3u << 24)          // read/write for privileged and unprivileged
#define RASR_AP_RO   (6u << 24)          // read-only for both
#define RASR_XN      (1u << 28)          // execute never

#define REGION_FLASH     0u
#define REGION_USER_DATA 1u
#define REGION_STACK     2u

extern uint32_t __user_data_start;      // linker script

static bool present;
static uint32_t nregions;

static uint32_t log2_u32(uint32_t v) {
    uint32_t n = 0;
    while (v > 1u) {
        v >>= 1;
        n++;
    }
    return n;
}

static void set_region(uint32_t region, uint32_t base, uint32_t rasr) {
    MMIO32(MPU_RBAR) = base | RBAR_VALID | region;
    MMIO32(MPU_RASR) = rasr;
}

void mpu_init(void) {
    // A real RP2040 reads 0x00000800 here: 8 data regions, unified. Anything
    // that does not look like that means there is no MPU (the emulator
    // returns 0xffffffff for registers it does not implement).
    uint32_t type = MMIO32(MPU_TYPE);
    nregions = (type >> 8) & 0xffu;
    present = (type & ~0xff00u) == 0 && nregions >= 3;
    if (!present) {
        nregions = 0;
        return;
    }

    set_region(REGION_FLASH, 0x10000000u,
               RASR_AP_RO | RASR_C | RASR_SIZE(24) | RASR_ENABLE);
    set_region(REGION_USER_DATA, (uint32_t)&__user_data_start,
               RASR_XN | RASR_AP_RW | RASR_S | RASR_C | RASR_B | RASR_SIZE(10) | RASR_ENABLE);
    set_region(REGION_STACK, 0, 0);   // filled in per task

    MMIO32(MPU_CTRL) = MPU_CTRL_ENABLE | MPU_CTRL_PRIVDEFENA;
    dsb();
    isb();
}

bool mpu_present(void) {
    return present;
}

uint32_t mpu_regions(void) {
    return nregions;
}

// Give the incoming task access to its own stack, and only its own. (The
// region is size-aligned, which is why task stacks are aligned to
// STACK_SIZE in task.c.)
void mpu_switch_to(const struct task *t) {
    if (!present) {
        return;
    }
    if (t->privileged) {
        set_region(REGION_STACK, 0, 0);   // privileged code ignores the MPU anyway
    } else {
        set_region(REGION_STACK, (uint32_t)t->stack_base,
                   RASR_XN | RASR_AP_RW | RASR_S | RASR_C | RASR_B |
                   RASR_SIZE(log2_u32(STACK_SIZE)) | RASR_ENABLE);
    }
}
