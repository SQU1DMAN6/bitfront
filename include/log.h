#ifndef BF_LOG_H
#define BF_LOG_H

/* A single diagnostic stream can be redirected and retained
 * by the caller. */
void bf_log (const char *category, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

#endif
