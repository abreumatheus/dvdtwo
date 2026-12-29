#include <sio.h>
#include <stdarg.h>
#include <stdio.h>
#include <timer.h>
#include "util.h"

void note(const char *fmt, ...)
{
#ifdef LOG  // to the serial port, which emulators show
    char s[256];
    va_list v;
    va_start(v, fmt); vsnprintf(s, sizeof s, fmt, v); va_end(v);
    sio_putsn(s); sio_putsn("\n");
#else
    (void)fmt;
#endif
}

u32 ms(void)
{
    static u32 last;
    static u64 ticks;
    u32 t = cpu_ticks();
    ticks += t - last;
    last = t;
    return ticks / 294912;
}
