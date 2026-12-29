#ifndef UTIL_H
#define UTIL_H

#include <tamtypes.h>

void note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  // only to the log
u32 ms(void);                                                          // call it at least every 14 seconds

#endif
