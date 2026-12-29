#include "pack.h"

#define SECTOR 2048

void pack_open(pack_t *p, const unsigned char *s)
{
    int at, size, head;
    p->kind = PACK_NOTHING;
    if (s[0] || s[1] || s[2] != 1 || s[3] != 0xba) return;
    p->clock = (s[4] >> 3 & 7u) << 30 | (s[4] & 3u) << 28 | s[5] << 20 | (s[6] >> 3) << 15 | (s[6] & 3) << 13 | s[7] << 5 | s[8] >> 3;
    for (at = 14 + (s[13] & 7); at + 9 < SECTOR; at += 6 + size) {
        const unsigned char *h = s + at;
        if (h[0] || h[1] || h[2] != 1) return;
        size = h[4] << 8 | h[5];
        if (at + 6 + size > SECTOR) return;
        if (h[3] == 0xe0) p->kind = PACK_VIDEO;
        else if (h[3] == 0xbd || (h[3] & 0xf8) == 0xc0) p->kind = PACK_SOUND;
        else continue;
        head = 9 + h[8];
        p->timed = h[7] >> 7;
        p->time = (h[9] >> 1 & 7u) << 30 | h[10] << 22 | (h[11] >> 1) << 15 | h[12] << 7 | h[13] >> 1;
        p->stream = h[3];
        p->first = 0;
        if (h[3] == 0xbd) {
            p->stream = h[head];
            if ((p->stream & 0xe0) == 0x20) {
                p->kind = PACK_SUBTITLE;
                head++;
            } else if ((p->stream & 0xf0) == 0x80 || (p->stream & 0xf8) == 0xa0) {
                p->first = (h[head + 2] << 8 | h[head + 3]) - 1;
                head += 4;
                if (p->stream >= 0xa0) {
                    p->pcm[0] = h[head]; p->pcm[1] = h[head + 1]; p->pcm[2] = h[head + 2];
                    head += 3;
                    p->first -= 3;
                }
                if (p->first < 0) { p->first = 0; p->timed = 0; }
            } else {
                p->kind = PACK_NOTHING;
                return;
            }
        }
        p->data = h + head;
        p->size = 6 + size - head;
        if (p->size <= 0) p->kind = PACK_NOTHING;
        return;
    }
}
