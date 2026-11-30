// syscall.c - user-side system call stubs.
//
// By the ARM calling convention (AAPCS), a function's first four arguments
// arrive in r0-r3 and its return value goes back in r0 (r0:r1 for 64 bits).
// The SVC instruction does not disturb r0-r3, and the hardware saves them in
// the exception frame, where the kernel finds them. The kernel writes its
// result into the frame's r0 slot, and the exception return reloads r0 with
// it. So each stub is literally two instructions: "svc #n" and "bx lr".
//
// "naked" tells GCC not to generate any prologue/epilogue, so these really
// are just those two instructions.
#include "user/syscall.h"
#include "kernel/syscall_numbers.h"

#define STR_(x) #x
#define STR(x)  STR_(x)
#define SYSCALL_STUB(num) __asm volatile("svc " STR(num) "\n bx lr")

__attribute__((naked)) void     sys_yield(void)                         { SYSCALL_STUB(SYS_YIELD); }
__attribute__((naked)) void     sys_sleep(uint32_t ms)                  { (void)ms; SYSCALL_STUB(SYS_SLEEP); }
__attribute__((naked)) bool     sys_sleep_until(uint32_t *l, uint32_t p) { (void)l; (void)p; SYSCALL_STUB(SYS_SLEEP_UNTIL); }
__attribute__((naked)) void     sys_exit(void)                          { SYSCALL_STUB(SYS_EXIT); }
__attribute__((naked)) uint32_t sys_ticks(void)                         { SYSCALL_STUB(SYS_TICKS); }
__attribute__((naked)) int      sys_write(const char *b, uint32_t n)    { (void)b; (void)n; SYSCALL_STUB(SYS_WRITE); }
__attribute__((naked)) int      sys_getc(void)                          { SYSCALL_STUB(SYS_GETC); }
__attribute__((naked)) void     sys_led(enum led_op op)                 { (void)op; SYSCALL_STUB(SYS_LED); }
__attribute__((naked)) int      sys_task_info(uint32_t i, struct task_info *o) { (void)i; (void)o; SYSCALL_STUB(SYS_TASK_INFO); }
__attribute__((naked)) uint64_t sys_uptime_us(void)                     { SYSCALL_STUB(SYS_UPTIME_US); }
__attribute__((naked)) int      sys_sem_create(int32_t v)               { (void)v; SYSCALL_STUB(SYS_SEM_CREATE); }
__attribute__((naked)) int      sys_sem_wait(uint32_t id, uint32_t t)   { (void)id; (void)t; SYSCALL_STUB(SYS_SEM_WAIT); }
__attribute__((naked)) int      sys_sem_post(uint32_t id)               { (void)id; SYSCALL_STUB(SYS_SEM_POST); }
__attribute__((naked)) int      sys_mutex_create(bool pi)               { (void)pi; SYSCALL_STUB(SYS_MUTEX_CREATE); }
__attribute__((naked)) int      sys_mutex_lock(uint32_t id)             { (void)id; SYSCALL_STUB(SYS_MUTEX_LOCK); }
__attribute__((naked)) int      sys_mutex_unlock(uint32_t id)           { (void)id; SYSCALL_STUB(SYS_MUTEX_UNLOCK); }
__attribute__((naked)) uint32_t sys_cpu_time(void)                      { SYSCALL_STUB(SYS_CPU_TIME); }
__attribute__((naked)) int      sys_sem_destroy(uint32_t id)            { (void)id; SYSCALL_STUB(SYS_SEM_DESTROY); }
__attribute__((naked)) int      sys_mutex_destroy(uint32_t id)          { (void)id; SYSCALL_STUB(SYS_MUTEX_DESTROY); }
__attribute__((naked)) int      sys_spawn(const char *n, void (*e)(void *), void *a, uint32_t p) {
    (void)n; (void)e; (void)a; (void)p; SYSCALL_STUB(SYS_SPAWN);
}
__attribute__((naked)) int      sys_kill(uint32_t id)                   { (void)id; SYSCALL_STUB(SYS_KILL); }
__attribute__((naked)) int      sys_self(void)                          { SYSCALL_STUB(SYS_SELF); }
__attribute__((naked)) int      sys_meminfo(struct mem_info *o)         { (void)o; SYSCALL_STUB(SYS_MEMINFO); }
__attribute__((naked)) int      sys_vm_alloc(uint32_t n, uint32_t f)    { (void)n; (void)f; SYSCALL_STUB(SYS_VM_ALLOC); }
__attribute__((naked)) int      sys_vm_read(uint32_t v, void *b, uint32_t n) { (void)v; (void)b; (void)n; SYSCALL_STUB(SYS_VM_READ); }
__attribute__((naked)) int      sys_vm_write(uint32_t v, const void *b, uint32_t n) { (void)v; (void)b; (void)n; SYSCALL_STUB(SYS_VM_WRITE); }
__attribute__((naked)) int      sys_vm_protect(uint32_t v, uint32_t n, uint32_t f) { (void)v; (void)n; (void)f; SYSCALL_STUB(SYS_VM_PROTECT); }
__attribute__((naked)) int      sys_vm_stat(struct vm_stats *o)         { (void)o; SYSCALL_STUB(SYS_VM_STAT); }
__attribute__((naked)) uint32_t sys_vm_pte(uint32_t t, uint32_t v)      { (void)t; (void)v; SYSCALL_STUB(SYS_VM_PTE); }
__attribute__((naked)) int      sys_vm_ctl(uint32_t op, uint32_t a)     { (void)op; (void)a; SYSCALL_STUB(SYS_VM_CTL); }
