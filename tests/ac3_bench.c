// Standalone PS2 benchmark. tests/ac3_bench.sh embeds the input so disc,
// controller and USB activity aren't part of the measurement.
#include <debug.h>
#include <kernel.h>
#include <sio.h>
#include <stdio.h>
#include <timer.h>
#include "../src/common/ac3dec.h"

__asm__(".pushsection .rodata\n.balign 16\nclip:\n.incbin \"clip.ac3\"\nclip_end:\n.popsection");
extern const unsigned char clip[], clip_end[];
static ac3dec_t decoder;
static short samples[2 * AC3_SAMPLES] __attribute__((aligned(16)));

// 294,912,000 ticks/s * 1536 samples / 48000 samples/s = 9,437,184.
#define FRAME_TICKS (2 * kBUSCLK / 48000 * AC3_SAMPLES)
static void report(const char *name, unsigned ticks)
{
    unsigned tenths = (1000ULL * ticks + FRAME_TICKS / 2) / FRAME_TICKS;
    char line[96];
    snprintf(line, sizeof line, "%s  %u ticks  %u.%u%% of frame\n", name, ticks, tenths / 10, tenths % 10);
    scr_printf("%s", line);
    sio_putsn(line);
}

int main(void)
{
    unsigned at = 0, bytes = (unsigned)clip_end - (unsigned)clip;
    unsigned frames = 0, bad = 0, worst = 0;
    unsigned long long total = 0;
    char line[96];
    init_scr();
    scr_printf("\n  dvdtwo  /  AC-3 to stereo at 48 kHz\n\n");
    ac3dec_init(&decoder);
    while (at + 6 <= bytes) {
        int size = ac3_size(clip + at);
        if (!size || at + size > bytes) break;
        u32 start = cpu_ticks();
        int ok = ac3dec_frame(&decoder, clip + at, samples);
        u32 elapsed = cpu_ticks() - start;
        if (elapsed > worst) worst = elapsed;
        total += elapsed;
        bad += !ok;
        frames++;
        at += size;
    }
    snprintf(line, sizeof line, "  %u frames, %u failed, %u bytes left\n", frames, bad, bytes - at);
    scr_printf("%s", line);
    sio_putsn(line);
    if (frames) {
        report("  Average", total / frames);
        report("  Slowest", worst);
    }
    SleepThread();
    return 0;
}
