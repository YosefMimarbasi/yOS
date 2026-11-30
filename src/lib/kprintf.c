// kprintf.c - a small printf engine shared by kprintf() and ksnprintf().
//
// The core, format(), knows nothing about where characters go: it calls an
// "emit" function for each one. kprintf() emits to the console; ksnprintf()
// emits into a buffer. This is the same design real C libraries use.
#include <stdbool.h>
#include <stdint.h>

#include "hal/uart.h"
#include "lib/kprintf.h"

typedef void (*emit_t)(char c, void *ctx);

static void emit_number(emit_t emit, void *ctx, uint64_t value, unsigned base,
                        bool upper, bool negative, int width, bool zero_pad,
                        bool left, int *count) {
    char digits[24];
    const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int n = 0;
    do {
        digits[n++] = set[value % base];   // generates digits in reverse
        value /= base;
    } while (value);

    int len = n + (negative ? 1 : 0);
    int pad = width > len ? width - len : 0;

    if (!left && !zero_pad) {
        for (; pad > 0; pad--, (*count)++) emit(' ', ctx);
    }
    if (negative) {
        emit('-', ctx);
        (*count)++;
    }
    if (!left && zero_pad) {
        for (; pad > 0; pad--, (*count)++) emit('0', ctx);
    }
    while (n) {
        emit(digits[--n], ctx);
        (*count)++;
    }
    for (; pad > 0; pad--, (*count)++) emit(' ', ctx);   // left-aligned padding
}

static int format(emit_t emit, void *ctx, const char *fmt, va_list ap) {
    int count = 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            emit(*fmt, ctx);
            count++;
            continue;
        }
        fmt++;                                   // skip '%'
        bool left = false, zero_pad = false;
        for (;; fmt++) {                         // flags
            if (*fmt == '-') left = true;
            else if (*fmt == '0') zero_pad = true;
            else break;
        }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {     // field width
            width = width * 10 + (*fmt++ - '0');
        }
        int longs = 0;
        while (*fmt == 'l') {                    // length modifier
            longs++;
            fmt++;
        }

        switch (*fmt) {
        case 'c':
            emit((char)va_arg(ap, int), ctx);
            count++;
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int len = 0;
            while (s[len]) len++;
            int pad = width > len ? width - len : 0;
            if (!left) for (; pad > 0; pad--, count++) emit(' ', ctx);
            for (; *s; s++, count++) emit(*s, ctx);
            for (; pad > 0; pad--, count++) emit(' ', ctx);
            break;
        }
        case 'd':
        case 'i': {
            int64_t v = longs >= 2 ? va_arg(ap, long long) : va_arg(ap, int);
            uint64_t mag = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
            emit_number(emit, ctx, mag, 10, false, v < 0, width, zero_pad, left, &count);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            uint64_t v = longs >= 2 ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned int);
            emit_number(emit, ctx, v, *fmt == 'u' ? 10 : 16, *fmt == 'X', false,
                        width, zero_pad, left, &count);
            break;
        }
        case 'p':
            emit('0', ctx);
            emit('x', ctx);
            count += 2;
            emit_number(emit, ctx, (uintptr_t)va_arg(ap, void *), 16, false, false,
                        8, true, false, &count);
            break;
        case '%':
            emit('%', ctx);
            count++;
            break;
        case '\0':
            return count;                        // format string ended after '%'
        default:                                 // unknown: print it verbatim
            emit('%', ctx);
            emit(*fmt, ctx);
            count += 2;
            break;
        }
    }
    return count;
}

// ---------------------------------------------------------------- console
static console_putc_t console_putc = uart_putc;

void console_set_output(console_putc_t putc) {
    console_putc = putc;
}

static void emit_console(char c, void *ctx) {
    (void)ctx;
    if (c == '\n') {
        console_putc('\r');   // terminals need carriage return + line feed
    }
    console_putc(c);
}

void kvprintf(const char *fmt, va_list ap) {
    format(emit_console, 0, fmt, ap);
}

void kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
}

// ---------------------------------------------------------------- buffer
struct buf_ctx {
    char  *buf;
    size_t size;
    size_t pos;
};

static void emit_buffer(char c, void *ctx) {
    struct buf_ctx *b = ctx;
    if (b->pos + 1 < b->size) {   // always leave room for the terminating NUL
        b->buf[b->pos] = c;
    }
    b->pos++;
}

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    struct buf_ctx b = {buf, size, 0};
    int n = format(emit_buffer, &b, fmt, ap);
    if (size) {
        buf[b.pos < size ? b.pos : size - 1] = '\0';
    }
    return n;
}

int ksnprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}
