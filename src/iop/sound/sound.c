// Sends Dolby Digital to the optical output, as it is. The argument is the address of a sound_status_t in main memory.
// How the sound chip wants it was learnt from SMS, by Eugene Plotnikov: the digital output takes its data straight from
// the input of core 0, twice as fast as normal sound, and only the half of it where the left channel would be.
#include <intrman.h>
#include <libsd.h>
#include <loadcore.h>
#include <sifman.h>
#include <sysclib.h>
#include <thbase.h>
#include <thsemap.h>
#include "../../common/optical.h"
#include "../../common/sound.h"

IRX_ID("sound", 1, 0);

#define HALF OPTICAL_HALF  // the DMA goes round two of these
#define UNCACHED(p) ((void *)((u32)(p) | 0xa0000000))

static u8 output[2 * HALF] __attribute__((aligned(64)));
static sound_slot_t slots[SOUND_SLOTS] __attribute__((aligned(64)));
static sound_control_t control __attribute__((aligned(64)));
static sound_status_t status[4] __attribute__((aligned(64)));
static int sent[4], sema;
static u32 target;

static int on_half(int core, void *arg)
{
    (void)core;
    (void)arg;
    iSignalSema(sema);
    return 1;
}

static void report(int played, u32 used, u32 gaps)
{
    static int n;
    SifDmaTransfer_t d;
    int state;
    sound_status_t *s = &status[n];
    if (sent[n] && sceSifDmaStat(sent[n]) >= 0) return;  // the next one will do
    s->played = played;
    s->used = used;
    s->gaps = gaps;
    s->slots = (u32)slots;
    s->control = (u32)&control;
    d.src = s;
    d.dest = (void *)target;
    d.size = sizeof *s;
    d.attr = 0;
    CpuSuspendIntr(&state);
    sent[n] = sceSifSetDma(&d, 1);
    CpuResumeIntr(state);
    n = (n + 1) % 4;
}

// Starts the output. Samples go through the mixer, as the sound of games does, and come out of the analogue output as well
static int go(int pcm)
{
    int i, state;
    if (pcm >= 0) sceSdBlockTrans(0, SD_TRANS_STOP, NULL, 0);
    memset(UNCACHED(output), 0, sizeof output);
    for (i = 0; i < 2; i++) {
        int in = pcm > 0 ? 0x7fff : 0, out = pcm > 0 ? 0x3fff : 0;
        sceSdSetParam(i | SD_PARAM_AVOLL, i ? in : 0);
        sceSdSetParam(i | SD_PARAM_AVOLR, i ? in : 0);
        sceSdSetParam(i | SD_PARAM_BVOLL, i ? 0 : in);
        sceSdSetParam(i | SD_PARAM_BVOLR, i ? 0 : in);
        sceSdSetParam(i | SD_PARAM_MVOLL, out);
        sceSdSetParam(i | SD_PARAM_MVOLR, out);
    }
    sceSdSetCoreAttr(SD_CORE_SPDIF_MODE, pcm > 0 ? 0x800 : 0x801);  // samples, or a bitstream, from a DVD
    DisableIntr(IOP_IRQ_DMA_SPU, &state);
    i = sceSdBlockTrans(0, SD_TRANS_LOOP | SD_TRANS_WRITE, output, sizeof output);
    EnableIntr(IOP_IRQ_DMA_SPU);
    return i;
}

static void play(void *arg)
{
    static optical_t o;
    int pcm = 0, played;
    (void)arg;
    for (;;) {
        WaitSema(sema);
        played = optical_fill(&o, UNCACHED(&control), UNCACHED(slots),
                              output + (sceSdBlockTransStatus(0, 0) >> 24 & 1 ? 0 : HALF));  // the half that isn't going out
        report(played, o.slot, o.gaps);
        if (o.pcm != pcm) go(pcm = o.pcm);
    }
}

int _start(int argc, char *argv[])
{
    iop_sema_t s = {0, 0, 0, 8};
    iop_thread_t t = {TH_C, 0, play, 0x800, 7};  // high, so that each half is filled in time
    if (argc != 2) return MODULE_NO_RESIDENT_END;
    target = strtoul(argv[1], NULL, 16);
    sema = CreateSema(&s);
    if (sceSdInit(0) < 0) return MODULE_NO_RESIDENT_END;
    sceSdSetTransIntrHandler(0, on_half, NULL);
    StartThread(CreateThread(&t), 0);
    return go(-1) < 0 ? MODULE_NO_RESIDENT_END : MODULE_RESIDENT_END;  // -1: a bitstream, and nothing was going on
}
