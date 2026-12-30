#include <string.h>
#include "../common/ac3.h"
#include "../common/dts.h"
#include "track.h"

#define JITTER 240  // samples. Times are rounded: PCM goes on without a gap unless they differ by more

int track_kind(int stream) { return (stream & 0xf8) == 0x80 ? SOUND_AC3 : (stream & 0xf8) == 0x88 ? SOUND_DTS : (stream & 0xf8) == 0xa0 ? SOUND_PCM : -1; }

int track_output(const track_t *t) { return t->stereo && t->kind == SOUND_AC3 ? SOUND_PCM : t->kind; }

void track_stereo(track_t *t, int on)
{
    t->stereo = on;
    t->continuous = 0;
}

void track_start(track_t *t, int stream)
{
    int kind = track_kind(stream);
    if (kind >= 0) t->kind = kind;
    t->have = t->marked = t->known = t->continuous = 0;
}

// Takes n bytes away, which are so many samples, and sees whether a time is given for what comes next
static void drop(track_t *t, int n, int samples)
{
    int i, k = 0;
    memmove(t->data, t->data + n, t->have -= n);
    t->next += samples;
    for (i = 0; i < t->marked; i++) {
        int at = t->marks[i].at - n, time = t->marks[i].time;
        if (at > 0) {
            t->marks[k].at = at;
            t->marks[k++].time = time;
        } else if (t->kind == SOUND_PCM ? !t->known || t->next - time + at / 4 > JITTER || time - at / 4 - t->next > JITTER : !at) {
            t->next = time - at / 4;
            t->known = 1;
        }
    }
    t->marked = k;
}

static void mark(track_t *t, int at, int time)
{
    t->marks[t->marked].at = at;
    t->marks[t->marked++].time = time;
}

void track_add(track_t *t, const pack_t *p, int time)
{
    const unsigned char *d = p->data;
    unsigned char *to;
    int n = p->size, first = p->first, i, c;
    if (t->have + n > TRACK_BYTES || t->marked == TRACK_MARKS) t->have = t->marked = t->known = t->continuous = 0;  // only if nobody took any
    to = t->data + t->have;
    if (t->kind != SOUND_PCM) {
        if (p->timed && first < n) mark(t, t->have + first, time);
        memcpy(to, d, n);
        t->have += n;
    } else {  // to two channels of 16 bits at 48 kHz, the other way round
        // ponytail: only the first two channels, as there is no room for more in the output
        int channels = (p->pcm[1] & 7) + 1, depth = p->pcm[1] >> 6, fast = p->pcm[1] >> 4 & 3;
        int group = depth ? channels * (depth == 1 ? 5 : 6) : channels * 4;  // bytes of two samples
        if (depth == 3 || fast > 1) return;
        if (p->timed) mark(t, t->have + first / group * (fast ? 4 : 8), time);
        for (i = first % group; i + group <= n; i += group)
            for (c = 0; c < (fast ? 1 : 2); c++) {
                const unsigned char *s = d + i + c * channels * 2, *right = channels > 1 ? s + 2 : s;
                *to++ = s[1]; *to++ = s[0]; *to++ = right[1]; *to++ = right[0];
            }
        t->have = to - t->data;
    }
    drop(t, 0, 0);
}

static int pcm_slot(track_t *t, int start, sound_slot_t *slot, int all)
{
    int from, n;
    if (t->have && !t->known) { t->next = start; t->known = 1; }
    if (t->have && t->next < start) {  // too late for this
        n = start - t->next;
        if (n > t->have / 4) n = t->have / 4;
        drop(t, n * 4, n);
    }
    from = t->next - start;
    n = SOUND_SAMPLES - from;
    if (!all && (!t->have || (n > 0 && t->have < n * 4))) return 0;
    if (!t->have || n <= 0) return 1;
    if (n > t->have / 4) n = t->have / 4;
    memset(slot->data, 0, SOUND_BYTES);
    memcpy(slot->data + from * 4, t->data, n * 4);
    drop(t, n * 4, n);
    slot->size = SOUND_BYTES;
    return 1;
}

static int frame_size(const track_t *t, int at)
{
    return t->kind == SOUND_AC3 ? ac3_size(t->data + at) : dts_size(t->data + at);
}

static int frame(const track_t *t, int at)  // its size, if all of it is there
{
    int size = t->have - at >= 8 ? frame_size(t, at) : 0;
    return t->have - at >= size ? size : 0;
}

int track_pending(const track_t *t)
{
    // A compressed frame can straddle a DVD cell command. Keep its prefix
    // for the next cell. A bad header (size 0) still needs resynchronising.
    if (t->kind == SOUND_PCM) return t->have >= 4;
    return t->have >= 8 && t->have >= frame_size(t, 0);
}

int track_slot(track_t *t, int start, sound_slot_t *slot, int all)
{
    const int step = t->kind == SOUND_AC3 ? AC3_SAMPLES : DTS_SAMPLES;
    int at, size, i;
    slot->kind = track_output(t);
    slot->size = 0;
    if (t->kind == SOUND_PCM) return pcm_slot(t, start, slot, all);
    for (i = 0; t->have - i >= 8 && !frame_size(t, i); i++);
    if (i) { drop(t, i, 0); t->continuous = 0; }
    while (t->known && t->next < start - step / 2 && (size = frame(t, 0))) {
        drop(t, size, step);  // too late: before counting what there is
        t->continuous = 0;
    }
    if (!all && !(t->known && frame(t, 0) && t->next >= start + SOUND_SAMPLES - step / 2))
        for (i = at = 0; i < SOUND_SAMPLES / step; i++, at += size)
            if (!(size = frame(t, at))) return 0;
    for (at = 0; at < SOUND_SAMPLES;) {
        size = frame(t, 0);
        if (size && !t->known) { t->next = start + at; t->known = 1; }
        if (size && t->next < start + at - step / 2) {  // too late
            drop(t, size, step);
            t->continuous = 0;
            continue;
        }
        if (size && t->next < start + at + step / 2) {
            if (t->kind == SOUND_AC3 && t->stereo) {
                if (!t->continuous) ac3dec_init(&t->decoder);
                t->continuous = ac3dec_frame(&t->decoder, t->data, slot->pcm);
                if (t->continuous) slot->size = SOUND_BYTES;
            } else if (t->kind == SOUND_AC3) slot->size = ac3_burst(slot->data, t->data, size);
            else {
                if (!slot->size) for (i = 0; i < at; i += step) dts_silence(slot->data + i * 4);
                dts_burst(slot->data + at * 4, t->data, size);
                slot->size = SOUND_BYTES;
            }
            drop(t, size, step);
        } else if (slot->size) dts_silence(slot->data + at * 4);
        at += step;
    }
    if (!slot->size) t->continuous = 0;
    return 1;
}
