// shell.c - read a line, split it into words, run the matching command.
//
// The shell is an ordinary unprivileged task. Everything it shows you (the
// task list, uptime, ...) it gets from the kernel through system calls,
// exactly like any other program would.
#include <stddef.h>

#include "lib/string.h"
#include "shell/shell.h"
#include "user/syscall.h"
#include "user/ulib.h"

#define LINE_MAX 80
#define ARGV_MAX 8
#define PROMPT   "yOS> "

// Control characters a terminal sends
#define KEY_CTRL_C    0x03
#define KEY_BACKSPACE 0x08
#define KEY_CTRL_U    0x15
#define KEY_ESC       0x1b
#define KEY_DEL       0x7f

static char history[LINE_MAX] USER_DATA;   // previous command, for the up arrow

static void erase_chars(int n) {
    while (n-- > 0) {
        uwrite("\b \b", 3);      // back up, overwrite with a space, back up
    }
}

// Read one line with minimal editing: backspace, Ctrl-U (erase line),
// Ctrl-C (cancel) and the up arrow (recall the previous command).
static int read_line(char *buf, int size) {
    int len = 0;
    for (;;) {
        int c = ugetc();
        if (c == '\r' || c == '\n') {
            uwrite("\n", 1);
            buf[len] = '\0';
            return len;
        } else if (c == KEY_BACKSPACE || c == KEY_DEL) {
            if (len > 0) {
                len--;
                erase_chars(1);
            }
        } else if (c == KEY_CTRL_U) {
            erase_chars(len);
            len = 0;
        } else if (c == KEY_CTRL_C) {
            uwrite("^C\n", 3);
            buf[0] = '\0';
            return 0;
        } else if (c == KEY_ESC) {
            // Arrow keys arrive as ESC '[' 'A'..'D'. Only up is supported.
            if (ugetc() == '[' && ugetc() == 'A') {
                erase_chars(len);
                strncpy_safe(buf, history, (size_t)size);
                len = (int)strlen(buf);
                uwrite(buf, (uint32_t)len);
            }
        } else if (c >= ' ' && c < KEY_DEL && len < size - 1) {
            buf[len++] = (char)c;
            char ch = (char)c;
            uwrite(&ch, 1);      // echo
        }
    }
}

// Split the line in place into words separated by spaces.
static int tokenize(char *line, char **argv) {
    int argc = 0;
    char *p = line;
    while (*p && argc < ARGV_MAX) {
        while (*p == ' ') {
            *p++ = '\0';
        }
        if (!*p) {
            break;
        }
        argv[argc++] = p;
        while (*p && *p != ' ') {
            p++;
        }
    }
    return argc;
}

static void execute(int argc, char **argv) {
    for (uint32_t i = 0; i < command_count; i++) {
        if (strcmp(argv[0], command_table[i].name) == 0) {
            command_table[i].run(argc, argv);
            return;
        }
    }
    uprintf("unknown command: %s (try 'help')\n", argv[0]);
}

int parse_uint(const char *s, uint32_t *out) {
    uint32_t v = 0, base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
    }
    if (!*s) {
        return -1;
    }
    for (; *s; s++) {
        uint32_t d;
        if (*s >= '0' && *s <= '9') d = (uint32_t)(*s - '0');
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = (uint32_t)(*s - 'a' + 10);
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = (uint32_t)(*s - 'A' + 10);
        else return -1;
        v = v * base + d;
    }
    *out = v;
    return 0;
}

void shell_task(void *arg) {
    (void)arg;
    char line[LINE_MAX];
    char *argv[ARGV_MAX];

    uprintf("\nyOS shell. Type 'help' for a list of commands.\n");
    for (;;) {
        uprintf(PROMPT);
        int len = read_line(line, sizeof line);
        if (len == 0) {
            continue;
        }
        strncpy_safe(history, line, sizeof history);
        int argc = tokenize(line, argv);
        if (argc > 0) {
            execute(argc, argv);
        }
    }
}
