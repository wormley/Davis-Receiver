#include "uart_log.h"

#include <stdio.h>
#include <stdarg.h>

void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
    fflush(stdout);
}
