#include <string.h>
#include "spu.h"

static int be16(const unsigned char *p) { return p[0] << 8 | p[1]; }

int spu_add(spu_t *s, const unsigned char *data, int size)
{
    if (size > SPU_MAX - s->have) size = SPU_MAX - s->have;
    memcpy(s->data + s->have, data, size);
    s->have += size;
    return s->have >= 4 && s->have >= be16(s->data);
}

void spu_look(const spu_t *s, unsigned elapsed, spu_look_t *l)
{
    const unsigned char *d = s->data;
    int end = be16(d), at = be16(d + 2), next, i;
    memset(l, 0, sizeof *l);
    if (end > s->have) return;
    for (;; at = next) {
        if (at + 4 > end) return;
        if (be16(d + at) * 1024u > elapsed) { l->changes = 1; return; }
        next = be16(d + at + 2);
        for (i = at + 4; i < end && d[i] != 0xff;) {
            const unsigned char *c = d + i + 1;
            static const char sizes[] = {1, 1, 1, 3, 3, 7, 5};
            if (d[i] == 7) { i += 1 + be16(c); continue; }  // ponytail: colours that change along the picture, for karaoke, are not done
            if (d[i] > 7 || i + sizes[d[i]] > end) return;
            switch (d[i]) {
            case 0: l->on = l->forced = 1; break;
            case 1: l->on = 1; break;
            case 2: l->on = 0; break;
            case 3: l->colour[3] = c[0] >> 4; l->colour[2] = c[0] & 15; l->colour[1] = c[1] >> 4; l->colour[0] = c[1] & 15; break;
            case 4: l->contrast[3] = c[0] >> 4; l->contrast[2] = c[0] & 15; l->contrast[1] = c[1] >> 4; l->contrast[0] = c[1] & 15; break;
            case 5:
                l->x0 = c[0] << 4 | c[1] >> 4; l->x1 = (c[1] & 15) << 8 | c[2];
                l->y0 = c[3] << 4 | c[4] >> 4; l->y1 = (c[4] & 15) << 8 | c[5];
                break;
            case 6: l->from[0] = be16(c); l->from[1] = be16(c + 2); break;
            }
            i += sizes[d[i]];
        }
        if (next <= at) return;  // the last one points to itself
    }
}

static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static void colours(unsigned *to, const unsigned char *number, const unsigned char *contrast, const unsigned char *palette)
{
    int i;
    for (i = 0; i < 4; i++) {
        const unsigned char *p = palette + 4 * number[i];
        int y = (p[1] - 16) * 298, cr = p[2] - 128, cb = p[3] - 128;
        to[i] = clamp((y + 409 * cr + 128) >> 8) | clamp((y - 208 * cr - 100 * cb + 128) >> 8) << 8 | clamp((y + 516 * cb + 128) >> 8) << 16
            | (unsigned)(contrast[i] + (contrast[i] > 7)) << 24;  // 0 to 16
    }
}

static int nibble(const spu_t *s, int *at) { int n = *at / 2 < s->have ? s->data[*at / 2] >> (*at & 1 ? 0 : 4) & 15 : 0; ++*at; return n; }

void spu_draw(const spu_t *s, const spu_look_t *l, const unsigned char *palette, const spu_button_t *b, unsigned *picture, int lines)
{
    unsigned normal[4], lit[4];
    int at[2] = {l->from[0] * 2, l->from[1] * 2}, y, end = be16(s->data) * 2;
    colours(normal, l->colour, l->contrast, palette);
    if (b) {
        unsigned char colour[4], contrast[4];
        int i;
        for (i = 0; i < 4; i++) {
            colour[i] = (unsigned)b->colours >> (16 + 4 * i) & 15;
            contrast[i] = b->colours >> 4 * i & 15;
        }
        colours(lit, colour, contrast, palette);
    }
    for (y = l->y0; y <= l->y1 && y < lines; y++) {
        int *p = &at[(y - l->y0) & 1], x = l->x0;
        while (x <= l->x1 && *p < end) {
            int v = 0, stop, least;
            for (least = 1; v < least && least <= 64; least *= 4) v = v << 4 | nibble(s, p);  // the longer the run, the more digits
            stop = v >> 2 ? x + (v >> 2) : l->x1 + 1;
            if (stop > l->x1 + 1) stop = l->x1 + 1;
            v &= 3;
            if (!(normal[v] >> 24) && !b) { x = stop; continue; }
            for (; x < stop; x++) {
                unsigned c = b && x >= b->x0 && x <= b->x1 && y >= b->y0 && y <= b->y1 ? lit[v] : normal[v], a = c >> 24, *to, old;
                if (!a || x >= 720) continue;
                to = picture + (y / 16 * 45 + x / 16) * 256 + y % 16 * 16 + x % 16;
                old = *to;
                *to = 0x80000000 | (((c & 0xff00ff) * a + (old & 0xff00ff) * (16 - a)) >> 4 & 0xff00ff)
                    | (((c >> 8 & 0xff) * a + (old >> 8 & 0xff) * (16 - a)) >> 4) << 8;
            }
        }
        *p = (*p + 1) & ~1;
    }
}
