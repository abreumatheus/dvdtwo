#include <kernel.h>
#include <libcdvd.h>
#include <string.h>
#include "../ee/util.h"
#include "disc.h"

#define BATCH 32
#define RAW 2064     // a sector as this command gives it: a header of 12 bytes, 2048 of data, and 4 to check them
#define TRIES 8

static u8 data[DISC_SLOTS][2048] __attribute__((aligned(64)));
static u32 lbns[DISC_SLOTS];
static u8 held[DISC_SLOTS];
static u8 raw[BATCH * RAW + 64] __attribute__((aligned(64)));
static u32 written, taken, oldest;      // taken by disc_get(); the oldest one that is still held
static u32 next, from, size, asked;     // the next to read; what is being read; sectors on the disc; what is wanted now
#define EDGE 16  // the end of a disc can be hard to read: not without being asked
static int reading, unwanted, tries;    // reading: how many
int disc_errors, disc_low = DISC_SLOTS;

static int begin(u32 lbn, int n)
{
    sceCdRMode mode = {0, SCECdSpinNom, SCECdSecS2048, 0};
    if (tries > TRIES / 2) mode.spindlctrl = SCECdSpinStm;  // slower
    from = lbn;
    if (!sceCdReadDVDV(lbn, n, raw, &mode)) return 0;
    reading = n;
    return 1;
}

int disc_poll(void)
{
    int i, n = reading, bad = 0;
    if (reading) {
        if (sceCdSync(1)) return 0;
        reading = 0;
        if (!unwanted) {
            bad = sceCdGetError() != 0;
            if (bad && ++tries < TRIES) n = 0;  // again
            else if (bad && n > 1) { n = 0; tries = TRIES - 2; }  // one by one from here on
            for (i = 0; i < n; i++, written++) {
                if (bad) memset(data[written % DISC_SLOTS], 0, 2048);
                else memcpy(data[written % DISC_SLOTS], raw + i * RAW + 12, 2048);
                lbns[written % DISC_SLOTS] = from + i;
            }
            next += n;
            if (n) tries = tries < TRIES - 2 ? 0 : bad ? TRIES - 2 : tries - 1;
            if (n && bad) { disc_errors++; note("sector %u can't be read", (unsigned)from); }
        } else n = 0;
        unwanted = 0;
    }
    i = tries >= TRIES - 2 ? 1 : BATCH;
    if (next + i > size - EDGE && next != asked) i = size - EDGE > next ? size - EDGE - next : 0;
    if (next + i > size) i = size > next ? size - next : 0;
    if (i && DISC_SLOTS - (written - oldest) >= (u32)i) begin(next, i);
    return n > 0;
}

static void tidy(void) { while (oldest != taken && !held[oldest % DISC_SLOTS]) oldest++; }

int disc_get(unsigned lbn)
{
    int ready;
    while (taken != written && lbns[taken % DISC_SLOTS] != lbn) {
        if (lbn - lbns[taken % DISC_SLOTS] < written - taken) taken++;  // a short step ahead
        else written = taken;
    }
    tidy();
    ready = written - taken;
    if (ready) {
        if (ready < disc_low) disc_low = ready;
        held[taken % DISC_SLOTS] = 1;
        return taken++ % DISC_SLOTS;
    }
    asked = lbn;
    if (next != lbn) {
        if (reading) unwanted = 1;
        next = lbn;
        tries = 0;
    }
    return -1;
}

u8 *disc_sector(int slot) { return data[slot]; }
unsigned disc_size(void) { return size; }
void disc_free(int slot) { held[slot] = 0; tidy(); }
void disc_drop(void) { memset(held, 0, sizeof held); tidy(); }

int disc_read(void *arg, unsigned lbn, int sectors, void *to)
{
    u8 *out = to;
    (void)arg;
    if (reading) {  // what was on its way is read again later
        sceCdSync(0);
        reading = unwanted = 0;
    }
    while (sectors) {
        int n = sectors < BATCH ? sectors : BATCH, i, try, ok = 0;
        for (try = 0; try < TRIES && !ok; try++) {
            if (!begin(lbn, n)) continue;
            sceCdSync(0);
            ok = sceCdGetError() == 0;
        }
        reading = 0;
        if (!ok) return 0;
        for (i = 0; i < n; i++) memcpy(out + i * 2048, raw + i * RAW + 12, 2048);
        out += n * 2048;
        lbn += n;
        sectors -= n;
    }
    return 1;
}

int disc_start(void)
{
    static u8 volume[2048];
    int type;
    sceCdInit(SCECdINIT);
    sceCdMmode(SCECdMmodeDvd);
    while ((type = sceCdGetDiskType()) == SCECdNODISC || (type >= SCECdDETCT && type <= SCECdUNKNOWN)) {
        volatile int wait = 1000000;
        while (wait--);
    }
    if (type != SCECdDVDV && type != SCECdDVDVR && type != SCECdPS2DVD) return 0;
    sceCdDiskReady(0);
    if (!disc_read(NULL, 16, 1, volume) || memcmp(volume + 1, "CD001", 5)) return 0;
    asked = 0;
    next = size = volume[80] | volume[81] << 8 | volume[82] << 16 | (u32)volume[83] << 24;
    return 1;
}
