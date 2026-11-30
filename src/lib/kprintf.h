// kprintf.h - formatted output for the kernel.
//
// Supported conversions: %c %s %d %i %u %x %X %p %%, with optional flags
// '-' (left-align) and '0' (zero-pad), a field width, and the length
// modifiers 'l' and 'll' (64-bit).
#ifndef LIB_KPRINTF_H
#define LIB_KPRINTF_H

#include <stdarg.h>
#include <stddef.h>

// Where kprintf() sends its characters. Starts out as the polled UART; the
// kernel swaps it once interrupt-driven output is available.
typedef void (*console_putc_t)(char c);
void console_set_output(console_putc_t putc);

void kprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void kvprintf(const char *fmt, va_list ap);
int  ksnprintf(char *buf, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int  kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);

#endif
