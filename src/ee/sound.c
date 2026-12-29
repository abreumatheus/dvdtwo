#include <kernel.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include "../common/sound.h"
#include "sound.h"

extern u8 sound_irx[], sound_irx_end[];

static sound_status_t status __attribute__((aligned(64)));
#define STATUS ((const volatile sound_status_t *)((u32)&status | 0x20000000))
const volatile int *sound_played;

// Slots stay here until they have been sent, and each control in a cache line of its own
static sound_slot_t slots[SOUND_SLOTS] __attribute__((aligned(64)));
static struct { sound_control_t c; u32 pad[12]; } control[SOUND_SLOTS] __attribute__((aligned(64)));
static u32 written, playing, n;

const char *sound_start(void)
{
    static char arg[12];
    int result = 0, id;
    u32 i;
    sound_played = &STATUS->played;
    SyncDCache(&status, &status + 1);
    if (SifLoadModule("rom0:LIBSD", 0, NULL) < 0) return "The sound library did not start";
    snprintf(arg, sizeof arg, "%x", (unsigned)&status);
    id = SifExecModuleBuffer(sound_irx, sound_irx_end - sound_irx, strlen(arg) + 1, arg, &result);
    if (id < 0 || result & 1) return "The sound module did not start";
    for (i = 0; !STATUS->control; i++)
        if (i > 20000000) return "The sound chip does not move";
    return NULL;
}

int sound_room(void) { return SOUND_SLOTS - (int)(written - STATUS->used); }
u32 sound_gaps(void) { return STATUS->gaps; }

static void send(sound_slot_t *slot)
{
    SifDmaTransfer_t d[2];
    int count = 0;
    sound_control_t *c = &control[n++ % SOUND_SLOTS].c;
    if (slot) {
        d[count].src = slot;
        d[count].dest = (void *)(STATUS->slots + (slot - slots) * sizeof *slot);
        d[count].size = slot->size ? (16 + slot->size + 15) & ~15 : 16;
        d[count++].attr = 0;
        SyncDCache(slot, slot + 1);
    }
    c->written = written;
    c->play = playing;
    SyncDCache(c, c + 1);
    d[count].src = c;
    d[count].dest = (void *)STATUS->control;
    d[count].size = sizeof *c;
    d[count++].attr = 0;
    while (!sceSifSetDma(d, count));
}

sound_slot_t *sound_slot(void) { return &slots[written % SOUND_SLOTS]; }

void sound_send(void)
{
    written++;
    send(&slots[(written - 1) % SOUND_SLOTS]);
}


int sound_end(void) { return written * SOUND_SAMPLES; }

void sound_drop(void)
{
    written = STATUS->used;
    send(NULL);
}

int sound_play(int on)
{
    int was = playing;
    playing = on;
    send(NULL);
    return was;
}
