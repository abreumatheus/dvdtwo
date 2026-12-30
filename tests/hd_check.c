// For an emulator: shows a test picture through hd.c, to compare what it draws with the same filters on the Mac (hd_check.py)
#include <kernel.h>
#include <sio.h>
#include <stdio.h>
#include "../src/dvd/hd.h"

#ifndef METHOD
#define METHOD 0
#endif
#ifndef LINES
#define LINES 480
#endif
#ifndef WIDE
#define WIDE 1
#endif
#ifndef INTERLACED
#define INTERLACED 0
#endif

int main(void)
{
    hd_picture_t p = {0, 20, LINES, WIDE, INTERLACED, 0};
    hd_stats_t s;
    char line[96];
    u32 *to, seed = 1;
    int x, y;
    if (!hd_init()) SleepThread();
    hd_method(METHOD);
    to = hd_next();
    for (y = 0; y < HD_LINES; y++) for (x = 0; x < HD_W; x++) {  // noise, edges and a slope, around something black
        int r, g, b;
        seed = seed * 1103515245 + 12345;
        r = seed >> 16 & 255; g = (x / 5 + y / 3 & 1) * 255; b = (x + y) * 255 / (HD_W + HD_LINES);
        // A horizontal sine wave at 3/8 cycles per source pixel, with room for overshoot.
        if (x < 336 && y >= 32 && y < 80) {
            static const u8 wave[] = {128, 185, 48, 185, 128, 71, 208, 71};
            r = wave[x % 8];
        }
        if (x >= 300 && x < 420 && y >= 200 && y < 260) r = g = b = 0;
        to[HD_BLOCK(x, y) + y % 16 * 16 + x % 16] = 0x80000000u | b << 16 | g << 8 | r;
    }
    SyncDCache(to, to + HD_W * HD_LINES);
    hd_unhurried(1);
    hd_queue(&p);
    for (;;) {
        for (x = 0; x < 100000000; x++) __asm__ volatile("");
        hd_stats(&s);
        snprintf(line, sizeof line, "RUNNING late %d torn %d busy %d us", s.late, s.torn, s.busy);
        sio_putsn(line); sio_putsn("\n");
    }
}
