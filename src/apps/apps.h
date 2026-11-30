// apps.h - user programs that the shell can start with "run <name>".
#ifndef APPS_APPS_H
#define APPS_APPS_H

#include <stdint.h>

struct app {
    const char *name;
    void (*entry)(void *arg);
    uint8_t priority;        // default priority
    const char *help;
};

extern const struct app app_table[];
extern const uint32_t app_count;

const struct app *app_find(const char *name);

// The priority-inversion experiment (apps/inversion.c). Runs in the caller
// (the shell) and returns when both rounds are done.
void inversion_demo(void);

// Virtual memory programs and printers (apps/vmapps.c)
void app_vmdemo(void *arg);
void app_vmsegv(void *arg);
void app_vmro(void *arg);
void app_thrash(void *arg);
void app_hotcold(void *arg);
void vm_print_page_table(uint32_t task_id);
void vm_print_stats(void);
void vm_print_frames(void);

#endif
