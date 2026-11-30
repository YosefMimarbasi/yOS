// syscall.h - the API that (unprivileged) tasks use to ask the kernel for
// things. Every function here is a tiny stub that executes "svc #n"; the
// kernel does the actual work in svc_handler().
#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include <stdbool.h>
#include <stdint.h>

// Snapshot of one task, copied out by sys_task_info().
struct task_info {
    uint8_t  id;
    uint8_t  priority;
    uint8_t  state;          // enum task_state
    uint8_t  privileged;
    char     name[12];
    uint32_t run_ticks;
};

enum led_op { LED_OFF = 0, LED_ON = 1, LED_TOGGLE = 2 };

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

#endif
