#ifdef _IOP
#include <sysclib.h>
#else
#include <string.h>
#endif
#include "ac3.h"
#include "dts.h"
#include "optical.h"
#include "silence.h"

int optical_fill(optical_t *o, const volatile sound_control_t *c, const sound_slot_t *slots, unsigned char *to)
{
    static unsigned char ac3[AC3_HEAD + sizeof silence_frame], dts[DTS_BURST];
    const sound_slot_t *s = &slots[o->slot % SOUND_SLOTS];
    const unsigned char *from = ac3;
    int n, i, size, at = o->at, playing, written;
    if (!ac3[0]) {
        ac3_burst(ac3, silence_frame, sizeof silence_frame);
        dts_silence(dts);
    }
    if (!at) {
        playing = c->play && o->slot != c->written;
        o->changing = playing && (int)s->kind != o->kind;
        if (o->changing) playing = 0;
        else if (o->playing && !playing && c->play) o->gaps++;
        o->playing = playing;
    }
    if (o->changing && at == SOUND_BYTES / 3) {
        o->kind = s->kind;
        o->pcm = o->kind == SOUND_PCM;
    }
    size = o->pcm ? 2048 : 1024;
    if (o->playing && s->size) {
        from = s->data;
        n = (int)s->size;
    } else if (o->changing || o->kind == SOUND_PCM) n = 0;
    else if (o->kind == SOUND_DTS) {
        from = dts;
        n = sizeof dts;
        at %= DTS_BURST;
    } else n = sizeof ac3;
    n -= at;
    if (n > 0) from += at;
    memset(to, 0, OPTICAL_HALF);
    if (n > size) n = size;
    if (o->pcm)
        for (i = 0; i + 4 <= n; i += 4) {
            unsigned char *left = to + i / 1024 * 1024 + i % 1024 / 2;
            left[0] = from[i]; left[1] = from[i + 1]; left[512] = from[i + 2]; left[513] = from[i + 3];
        }
    else {
        if (n > 0) memcpy(to, from, n < 512 ? n : 512);
        if (n > 512) memcpy(to + 1024, from + 512, n - 512);
    }
    playing = o->playing;
    if ((o->at += size) == SOUND_BYTES) {
        o->at = 0;
        o->slot += playing;
    }
    written = playing ? size / 4 : 0;
    o->samples += written;
    i = o->samples - written - o->before;  // what comes out now was written one half ago
    o->before = written;
    return i;
}
