// syscall.h - the API that (unprivileged) tasks use to ask the kernel for
// things. Every function here is a tiny stub that executes "svc #n"; the
// kernel does the actual work in svc_handler().
#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include <stdbool.h>
#include <stdint.h>

#include "kernel/errors.h"
#include "vm/vm.h"

// User tasks may only touch their own stack and this one shared 1 KB area
// (enforced by the MPU on real hardware; see kernel/mpu.c). A global that
// user code reads or writes must be declared with USER_DATA, and must start
// out as zero:
//     static int counter USER_DATA;
#define USER_DATA __attribute__((section(".user_data")))

// Memory layout, filled in by sys_meminfo() (for the shell's "mem" command).
struct mem_info {
    uint32_t flash_start, flash_end;       // code + constants
    uint32_t ram_start, ram_end;
    uint32_t statics_end;                  // end of all global variables
    uint32_t user_data_start, user_data_end;
    uint32_t stacks_start, stacks_size;    // all task stacks
    uint32_t frames_start, frames_size;    // VM page frames
    uint32_t swap_start, swap_size;        // VM swap area
    uint32_t main_stack_size;              // kernel/exception stack at the top
    uint32_t mpu_regions;                  // 0 = no MPU (e.g. the emulator)
};

// Snapshot of one task, copied out by sys_task_info().
struct task_info {
    uint8_t  id;
    uint8_t  priority;
    uint8_t  state;          // enum task_state
    uint8_t  privileged;
    char     name[12];
    uint32_t run_ticks;
    uint32_t stack_used;     // high-water mark, bytes
    uint32_t stack_size;
};

enum led_op { LED_OFF = 0, LED_ON = 1, LED_TOGGLE = 2 };

// Timeouts for sys_sem_wait(), in milliseconds.
#define WAIT_FOREVER 0u            // block until posted
#define NO_WAIT      0xffffffffu   // never block: fail with E_AGAIN instead

#define SEM_CONSOLE_RX 0u          // posted once per received character

void     sys_yield(void);
void     sys_sleep(uint32_t ms);
bool     sys_sleep_until(uint32_t *last_wake, uint32_t period);
void     sys_exit(void) __attribute__((noreturn));
uint32_t sys_ticks(void);
int      sys_write(const char *buf, uint32_t len);
int      sys_getc(void);                         // -1 if no input waiting
void     sys_led(enum led_op op);
int      sys_task_info(uint32_t index, struct task_info *out);  // 0 ok, -1 empty slot
uint64_t sys_uptime_us(void);

int      sys_sem_create(int32_t initial);              // id, or -1
int      sys_sem_wait(uint32_t id, uint32_t timeout_ms); // 0, E_TIMEDOUT or E_AGAIN
int      sys_sem_post(uint32_t id);
int      sys_mutex_create(bool priority_inheritance); // id, or -1
int      sys_mutex_lock(uint32_t id);
int      sys_mutex_unlock(uint32_t id);
uint32_t sys_cpu_time(void);        // CPU time this task has used, in ms
int      sys_sem_destroy(uint32_t id);
int      sys_mutex_destroy(uint32_t id);

// Start a new (unprivileged) task running entry(arg). Returns its id.
int      sys_spawn(const char *name, void (*entry)(void *), void *arg, uint32_t priority);
int      sys_kill(uint32_t id);
int      sys_self(void);             // the calling task's id
int      sys_meminfo(struct mem_info *out);

// Virtual memory (see vm/vm.h). Virtual addresses live in the calling
// task's own 64 KB address space; they are NOT ordinary pointers.
int      sys_vm_alloc(uint32_t bytes, uint32_t flags);              // vaddr or error
int      sys_vm_read(uint32_t vaddr, void *buf, uint32_t len);      // bytes or error
int      sys_vm_write(uint32_t vaddr, const void *buf, uint32_t len);
int      sys_vm_protect(uint32_t vaddr, uint32_t len, uint32_t flags);
int      sys_vm_stat(struct vm_stats *out);
uint32_t sys_vm_pte(uint32_t task_id, uint32_t vpn);               // raw PTE
int      sys_vm_ctl(uint32_t op, uint32_t arg);                     // VM_CTL_*

#endif
