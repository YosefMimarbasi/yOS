// commands.c - the shell's built-in commands.
//
// To add a command: write a function with the signature
//     static void cmd_xxx(int argc, char **argv)
// and add a line for it to command_table at the bottom.
#include <stddef.h>

#include "apps/apps.h"
#include "kernel/kernel.h"
#include "lib/string.h"
#include "shell/shell.h"
#include "user/syscall.h"
#include "user/ulib.h"

static const char *state_name(uint8_t s) {
    static const char *const names[] = {"unused", "ready", "running", "sleeping", "blocked", "dead"};
    return s < sizeof names / sizeof names[0] ? names[s] : "?";
}

static void cmd_help(int argc, char **argv) {
    (void)argc; (void)argv;
    uprintf("Commands:\n");
    for (uint32_t i = 0; i < command_count; i++) {
        uprintf("  %-22s %s\n", command_table[i].usage, command_table[i].help);
    }
}

static void cmd_echo(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        uprintf(i + 1 < argc ? "%s " : "%s", argv[i]);
    }
    uprintf("\n");
}

static void cmd_uptime(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t us = sys_uptime_us();
    uint32_t s = (uint32_t)(us / 1000000u);
    uprintf("uptime: %lu ms (%lu min %lu s)\n", sys_ticks(), s / 60, s % 60);
}

static void cmd_ps(int argc, char **argv) {
    (void)argc; (void)argv;
    uint32_t now = sys_ticks();
    uprintf("ID NAME        PRIO MODE  STATE     CPU%%  STACK\n");
    for (uint32_t i = 0; i < MAX_TASKS; i++) {
        struct task_info ti;
        if (sys_task_info(i, &ti) != 0) {
            continue;
        }
        uprintf("%2u %-11s %4u %-5s %-9s %3lu  %4lu/%lu\n", ti.id, ti.name, ti.priority,
                ti.privileged ? "kern" : "user", state_name(ti.state),
                now ? ti.run_ticks * 100 / now : 0, ti.stack_used, ti.stack_size);
    }
}

static void cmd_apps(int argc, char **argv) {
    (void)argc; (void)argv;
    uprintf("NAME     PRIO  DESCRIPTION\n");
    for (uint32_t i = 0; i < app_count; i++) {
        uprintf("%-8s %4u  %s\n", app_table[i].name, app_table[i].priority, app_table[i].help);
    }
}

static void cmd_run(int argc, char **argv) {
    if (argc < 2) {
        uprintf("usage: run <app> [arg] [prio]   (see 'apps')\n");
        return;
    }
    const struct app *app = app_find(argv[1]);
    if (!app) {
        uprintf("run: no such app '%s'\n", argv[1]);
        return;
    }
    uint32_t arg = 0, prio = app->priority;
    if (argc >= 3 && parse_uint(argv[2], &arg) != 0) {
        uprintf("run: arg must be a number\n");
        return;
    }
    if (argc >= 4 && parse_uint(argv[3], &prio) != 0) {
        uprintf("run: prio must be a number\n");
        return;
    }
    int id = sys_spawn(app->name, app->entry, (void *)arg, prio);
    if (id < 0) {
        uprintf("run: failed (error %d)\n", id);
    } else {
        uprintf("started '%s' as task %d at priority %lu\n", app->name, id, prio);
    }
}

static void cmd_kill(int argc, char **argv) {
    uint32_t id;
    if (argc != 2 || parse_uint(argv[1], &id) != 0) {
        uprintf("usage: kill <id>\n");
        return;
    }
    int r = sys_kill(id);
    if (r == 0) {
        uprintf("killed task %lu\n", id);
    } else if (r == E_PERM) {
        uprintf("kill: task %lu is a kernel task\n", id);
    } else {
        uprintf("kill: no task %lu\n", id);
    }
}

static void cmd_inversion(int argc, char **argv) {
    (void)argc; (void)argv;
    uprintf("Running the priority inversion experiment (about 0.4 s)...\n");
    inversion_demo();
}

static void cmd_vm(int argc, char **argv) {
    uint32_t id;
    if (argc == 1) {
        vm_print_stats();
        vm_print_frames();
    } else if (argc == 2 && parse_uint(argv[1], &id) == 0) {
        vm_print_page_table(id);
    } else if (argc == 2 && strcmp(argv[1], "reset") == 0) {
        sys_vm_ctl(VM_CTL_RESET_STATS, 0);
        uprintf("vm statistics reset\n");
    } else if (argc == 3 && strcmp(argv[1], "policy") == 0 &&
               (strcmp(argv[2], "fifo") == 0 || strcmp(argv[2], "clock") == 0)) {
        bool clock = strcmp(argv[2], "clock") == 0;
        sys_vm_ctl(VM_CTL_SET_POLICY, clock ? VM_POLICY_CLOCK : VM_POLICY_FIFO);
        uprintf("page replacement policy: %s\n", argv[2]);
    } else {
        uprintf("usage: vm [id] | vm reset | vm policy fifo|clock\n");
    }
}

static void cmd_mem(int argc, char **argv) {
    (void)argc; (void)argv;
    struct mem_info m;
    sys_meminfo(&m);
    uprintf("FLASH 0x%08lx-0x%08lx  code + constants (%lu bytes)\n", m.flash_start, m.flash_end,
            m.flash_end - m.flash_start);
    uprintf("RAM   0x%08lx-0x%08lx  all globals (%lu bytes), including:\n", m.ram_start,
            m.statics_end, m.statics_end - m.ram_start);
    uprintf("        0x%08lx  user data, shared by user tasks (%lu bytes)\n", m.user_data_start,
            m.user_data_end - m.user_data_start);
    uprintf("        0x%08lx  task stacks (%lu bytes)\n", m.stacks_start, m.stacks_size);
    uprintf("        0x%08lx  VM swap area (%lu bytes)\n", m.swap_start, m.swap_size);
    uprintf("        0x%08lx  VM page frames (%lu bytes)\n", m.frames_start, m.frames_size);
    uprintf("      0x%08lx-0x%08lx  main stack (kernel + interrupts, %lu bytes)\n",
            m.ram_end - m.main_stack_size, m.ram_end, m.main_stack_size);
    uprintf("      %lu bytes of RAM unused\n", m.ram_end - m.main_stack_size - m.statics_end);
    if (m.mpu_regions) {
        uprintf("MPU   present, %lu regions: user tasks see only flash, user data, own stack\n",
                m.mpu_regions);
    } else {
        uprintf("MPU   not present (emulator): protection is by software checks only\n");
    }
}

static void cmd_clear(int argc, char **argv) {
    (void)argc; (void)argv;
    uprintf("\x1b[2J\x1b[H");   // ANSI: clear screen, cursor to top-left
}

const struct command command_table[] = {
    {"help",      "help",                   "show this list",                     cmd_help},
    {"echo",      "echo <words>",           "print the words back",               cmd_echo},
    {"uptime",    "uptime",                 "time since boot",                    cmd_uptime},
    {"ps",        "ps",                     "list tasks",                         cmd_ps},
    {"apps",      "apps",                   "list programs you can run",          cmd_apps},
    {"run",       "run <app> [arg] [prio]", "start a program as a new task",      cmd_run},
    {"kill",      "kill <id>",              "stop a task",                        cmd_kill},
    {"inversion", "inversion",              "priority inversion experiment",      cmd_inversion},
    {"vm",        "vm [id|reset|policy p]", "memory stats / page table / policy", cmd_vm},
    {"mem",       "mem",                    "memory map and protection",          cmd_mem},
    {"clear",     "clear",                  "clear the screen",                   cmd_clear},
};
const uint32_t command_count = sizeof command_table / sizeof command_table[0];
