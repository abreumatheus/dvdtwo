// For an emulator with a host: folder: decodes host:clip.m2v and writes what the decoder made, before it becomes RGB, to
// host:out.mb, to compare with ffmpeg's (decode_check.py). libmpeg.c needs -D_MPEG_CSCImage=take
#include <kernel.h>
#include <sio.h>
#include <timer.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <ee_regs.h>
#include <dma.h>
#include "../src/ee/mpeg/libmpeg.h"

static u8 *film;
static int size, fed, out, taken;

// With -DTEST_DENOISE also link denoise.c and denoise.S. Use 0 for
// frame neighbours and 1 for field neighbours, regardless of stream flags.
#ifdef TEST_DENOISE
#include "../src/dvd/denoise.h"
static u8 filtered[45 * 36 * 384] __attribute__((aligned(64)));
static void *filter(const void *frame, int cols, int rows, int flags)
{
    (void)flags;
    if (cols > 45 || rows > 36) SleepThread();
    denoise(filtered, frame, cols, rows, TEST_DENOISE);
    return filtered;
}
#endif

// Time MPEG reconstruction up to colour conversion, excluding host writes.
static u32 start, worst;
static u64 total;

int take(void *from, void *to, int blocks)
{
    u32 ticks = cpu_ticks() - start;
    (void)to;
    total += ticks;
    if (ticks > worst) worst = ticks;
    write(out, from, blocks * 384);
    taken++;
    return 1;
}

static int feed(void *arg)
{
    int n = size - fed;
    (void)arg;
    if (!n) return 0;
    if (n > 32768) n = 32768;
    while (*R_EE_D4_CHCR & 0x100);
    *R_EE_D4_MADR = (u32)(film + fed) & 0x1fffffff;
    *R_EE_D4_QWC = n >> 4;
    *R_EE_D4_CHCR = 0x101;
    fed += n;
    return 1;
}
static void *on_sequence(void *arg, MPEGSequenceInfo *si) { (void)si; return arg; }

int main(void)
{
    static u8 nowhere[64];
    char line[96];
    s64 number;
    u32 t;
    int f = open("host:clip.m2v", O_RDONLY), n;
    n = lseek(f, 0, SEEK_END); lseek(f, 0, SEEK_SET);
    size = (n + 4 + 512 + 15) & -16;
    film = memalign(64, size);
    memset(film, 0, size);
    for (t = 0; (int)t < n; t += 65536) read(f, film + t, n - (int)t < 65536 ? n - (int)t : 65536);
    memcpy(film + n, "\0\0\1\xb7", 4);  // an end code
    FlushCache(0);
    out = open("host:out.mb", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    dma_reset();
    MPEG_Initialize(feed, NULL, on_sequence, nowhere, &number);
#ifdef TEST_DENOISE
    MPEG_Filter = filter;
#endif
    while (!MPEG_Ended) {  // no further: without data it hangs
        start = cpu_ticks();
        MPEG_Picture(nowhere, &number);
    }
    close(out);
    for (;;) {
        snprintf(line, sizeof line, "DONE %d pictures, EE ticks per picture avg %u worst %u\n",
                 taken, taken ? (unsigned)(total / taken) : 0, (unsigned)worst);
        sio_putsn(line);
        for (t = 0; t < 100000000; t++) __asm__ volatile("");
    }
}
