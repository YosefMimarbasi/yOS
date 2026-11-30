// shell.h - the interactive command shell.
#ifndef SHELL_SHELL_H
#define SHELL_SHELL_H

#include <stdint.h>

struct command {
    const char *name;
    const char *usage;
    const char *help;
    void (*run)(int argc, char **argv);
};

extern const struct command command_table[];
extern const uint32_t command_count;

// The shell's task entry point (runs unprivileged, like any other app).
void shell_task(void *arg);

// Parse a decimal or 0x-prefixed hexadecimal number. Returns 0 on success.
int parse_uint(const char *s, uint32_t *out);

#endif
