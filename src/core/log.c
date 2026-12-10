#include "../../include/log.h"

#include <stdarg.h>
#include <stdio.h>

void bf_log (
    const char *category, const char *format, ...
)
{
    va_list args;
    fprintf(stderr, "[%s] ", category);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}
