// main.c - kernel entry point: bring up the hardware, start the first tasks,
// and hand the CPU to the scheduler.
#include <stdint.h>

#include "apps/apps.h"
#include "hal/clocks.h"
#include "hal/gpio.h"
#include "hal/rp2040.h"
#include "hal/timer.h"
#include "hal/uart.h"
#include "kernel/console.h"
#include "kernel/mpu.h"
#include "kernel/sched.h"
#include "kernel/task.h"
#include "lib/kprintf.h"
#include "shell/shell.h"
#include "vm/vm.h"

int main(void) {
    clocks_init();          // 125 MHz from the crystal; must come first
    timer_init();
    uart_init(UART_BAUD);
    gpio_init_output(LED_PIN);

    uint32_t chip = MMIO32(SYSINFO_CHIP_ID);
    kprintf("\nyOS booting\n");
    kprintf("  chip: part 0x%04lx, revision B%lu\n", (chip >> 12) & 0xffff, chip >> 28);
    kprintf("  clk_sys: %lu Hz\n", (uint32_t)CLK_SYS_HZ);

    mpu_init();
    if (mpu_present()) {
        kprintf("  MPU: %lu regions, user tasks confined to code + own stack + user data\n",
                mpu_regions());
    } else {
        kprintf("  MPU: not present (emulator?): relying on software checks only\n");
    }

    sched_init();
    vm_init();
    console_init();
    task_create("shell", shell_task, 0, 3, TASK_USER);
    task_create("blink", app_find("blink")->entry, 0, 4, TASK_USER);   // heartbeat LED
    kprintf("Starting the scheduler.\n");
    sched_start();   // never returns
}
