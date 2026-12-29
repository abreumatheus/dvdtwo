// Subtitles and the buttons of menus: pictures of four colours, with their own little programs. No PS2 calls.
#ifndef SPU_H
#define SPU_H

#define SPU_MAX 65536
#define SPU_BYTES 53220  // the most on a DVD

typedef struct {
    unsigned char data[SPU_MAX];
    int have;
} spu_t;

typedef struct {
    int on, forced;            // forced: also shown if the viewer wants no subtitles
    int changes;               // another moment comes later
    unsigned char colour[4], contrast[4];  // numbers in the palette, and 0 (nothing) to 15
    int x0, y0, x1, y1;        // the last ones still belong to it
    int from[2];               // where the lines of each field start in data
} spu_look_t;

int spu_add(spu_t *s, const unsigned char *data, int size);  // a piece. 1: it is whole now. Start the next one with have = 0

void spu_look(const spu_t *s, unsigned elapsed, spu_look_t *look);  // so many 1/90000 s after its time

// A button that is lit: other colours inside a part of the picture. As in the disc's own tables
typedef struct { int x0, y0, x1, y1, colours; } spu_button_t;

// Draws on a picture 720 pixels wide in blocks of 16x16 of R, G, B, x. The palette has 16 times 0, Y, Cr, Cb
void spu_draw(const spu_t *s, const spu_look_t *look, const unsigned char *palette, const spu_button_t *button, unsigned *picture, int lines);

#endif
