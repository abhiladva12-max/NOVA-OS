/* Freestanding library: strings, formatting, logging. */
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OS_NAME "NEW DESKTOP OS"
#define OS_VERSION "0.1.0"

#ifdef HOSTED
#include <string.h>
#else
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
#endif

/* Copy at most n-1 characters and always terminate. */
void kstrlcpy(char *dst, const char *src, size_t n);

/* Supports %s %c %d %i %u %x %X %p %%, widths, '0', '-', and l/ll/z. */
int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t n, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#define LOG_LINES 64
#define LOG_LINE_LEN 100

void log_set_sink(void (*sink)(const char *line));
void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int log_count(void);                /* lines currently kept */
const char *log_line(int index);    /* 0 = oldest kept line */
