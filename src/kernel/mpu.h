// mpu.h - memory protection for user tasks.
#ifndef KERNEL_MPU_H
#define KERNEL_MPU_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/task.h"

void mpu_init(void);                       // detect, set fixed regions, enable
bool mpu_present(void);
uint32_t mpu_regions(void);
void mpu_switch_to(const struct task *t);  // called on every context switch

#endif
