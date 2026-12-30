#include <kernel.h>
#include <malloc.h>
#include <string.h>
#include <dma.h>
#include <ee_regs.h>
#include <graph.h>
#include <gs_privileged.h>
#include <timer.h>
#include "hd.h"

#define PHYS(p) ((u32)(p) & 0x1fffffff)
#define W 960
#define H SCALE_ROWS
#define STRIP 30
#define STRIPS (H / STRIP)
#define PICTURES 4

// Graphics memory, in pages of 8 KB: 64x32 pixels
#define FRAME 0                    // 15 x 17: the field on screen
#define SOURCE (FRAME + 255)       // 12 x 18: the picture
#define BETWEEN (SOURCE + 216)     // 12 x 1: a strip with its final lines, but the columns of the picture
#define WEIGHTS (BETWEEN + 12)     // one page of column weights, one row per step

// Registers
enum { PRIM, RGBAQ, UV = 3, XYZ2 = 5, TEX0 = 6, CLAMP = 8, TEX1 = 0x14, XYOFFSET = 0x18, PRMODECONT = 0x1a, TEXFLUSH = 0x3f, SCISSOR = 0x40,
       ALPHA = 0x42, COLCLAMP = 0x46, TEST = 0x47, FRAMEBUF = 0x4c, ZBUF = 0x4e, BITBLTBUF = 0x50, TRXPOS, TRXREG, TRXDIR };
#define SPRITE 6
#define TEXTURED (1 << 4 | 1 << 8)
#define BLENDED (1 << 6)
#define SECOND (1 << 9)  // for the columns: the second set of registers. The first one is for the lines
#define TEXTURE(page, width, alpha) ((u64)((page) * 32) | (u64)(width) << 14 | 10ull << 26 | 10ull << 30 | (u64)(alpha) << 34 | 1ull << 35)
#define TARGET(page, width, mask) ((u64)(page) | (u64)(width) << 16 | (u64)(mask) << 32)
#define POINT(x, y) ((u64)(x) | (u64)(y) << 16)  // in 1/16 of a pixel
#define DOWN 1024        // where the first line of a strip is, before XYOFFSET puts it in its place

#define BEAM_FIELD 562   // lines from a field to the next
#define BEAM_TOP 22      // of which come before the picture
#define TICK 8           // lines

static u32 *picture[PICTURES];
static hd_picture_t info[PICTURES];
static u64 *upload[PICTURES], *state;
static u64 *strips[2][2][3][STRIPS][2];  // [576][odd field][whole, top, bottom][strip][wide]
static u64 *columns[2][STRIPS];
// In u64s, at most 126 for the first tap, 158 per blend, 124 for the
// twelve pages and 8 for the two chains. Allow 4096 for both column lists.
#define STRIP_WORDS (126 + 158 * (SCALE_STEPS - 1) + 124 + 8)
#define LIST_WORDS (4096 + 2 * 2 * 3 * STRIPS * STRIP_WORDS)
static u64 *memory;
static int method, swap;

static const volatile int *clock;
static volatile int queued, shown, unhurried, late, torn, busy_most, low, high;
static volatile int fields, ticks, odd, odd_field;  // now on screen; which of the two field odd_field was
static volatile int target, step = -1, stopped, again;  // field that is being drawn, and how far
static int now, next, since, busy, busy_since;

// Lists for the graphics chip

static u64 *q;
static void tag(int kind, int quadwords, const void *at) { *q++ = (u64)quadwords | (u64)kind << 28 | (u64)PHYS(at) << 32; *q++ = 0; }
#define DMA_CNT 1
#define DMA_NEXT 2
#define DMA_REF 3
#define DMA_CALL 5
#define DMA_RET 6
#define DMA_END 7
static void set(int reg, u64 value) { *q++ = value; *q++ = reg; }
static void set_many(int count, int last) { *q++ = (u64)count | (u64)last << 15 | 1ull << 60; *q++ = 0xe; }

static u64 blend(int op, int from_target)  // the weight comes from there, or from what is drawn
{
    return (op == SCALE_AWAY ? 1 : 1 << 2) | (u64)from_target << 4 | 1ull << 6;
}

static void sprite(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1)
{
    *q++ = POINT(u0, v0); *q++ = POINT(x0, y0);
    *q++ = POINT(u1, v1); *q++ = POINT(x1, y1);
}
static void sprites(int count, int last) { *q++ = (u64)count | (u64)last << 15 | 1ull << 58 | 4ull << 60; *q++ = 0x5353; }

// A strip of lines, for a column of 64 pixels, which is a page: the chip loses time when it goes from one to another
static u64 *line_strip(const scale_row_t *row, int height, int kind)
{
    u64 *data = q, *start, *last_head;
    int i, s, column;
    // The first tap always has weight 128. Copy it directly, grouping
    // consecutive source lines at 1:1, or repeating a line for a field.
    int last = (kind ? height / 2 : height) - 1, n = 0;
    set_many(1, 0);
    set(PRIM, SPRITE | TEXTURED);
    last_head = q;
    q += 2;
    for (i = 0; i < STRIP;) {
        int line = row[i].base < 0 ? 0 : row[i].base > last ? last : row[i].base, j = i + 1;
        int stride = !kind && j < STRIP && row[j].base == line + 1;
        while (j < STRIP && row[j].base == line + stride * (j - i) && row[j].base <= last) j++;
        if (kind) line = 2 * line + kind - 1;
        sprite(0, i * 16, 64 * 16, j * 16, 8, line * 16 + 8, 64 * 16 + 8, (line + stride * (j - i)) * 16 + 8);
        n++;
        i = j;
    }
    last_head[0] = (u64)n | 1ull << 58 | 4ull << 60;
    last_head[1] = 0x5353;
    for (s = 1; s < SCALE_STEPS; s++) {
        u64 *start_step = q, *head;
        n = 0;
        set_many(2, 0);
        set(PRIM, SPRITE | TEXTURED | BLENDED);
        set(ALPHA, blend(scale_steps[s].op, 0));
        head = q;
        q += 2;
        for (i = 0; i < STRIP; i++) {
            int line = row[i].base + scale_steps[s].tap;
            if (!row[i].weight[s]) continue;
            line = line < 0 ? 0 : line > last ? last : line;
            if (kind) line = 2 * line + kind - 1;
            *q++ = (u64)row[i].weight[s] << 24 | 0x3f800000ull << 32;
            sprite(0, i * 16, 64 * 16, (i + 1) * 16, 8, line * 16 + 8, 64 * 16 + 8, line * 16 + 8);
            n++;
        }
        if (!n) { q = start_step; continue; }
        if (n & 1) *q++ = 0;
        head[0] = (u64)n | 1ull << 58 | 5ull << 60;
        head[1] = 0x53531;
        last_head = head;
    }
    last_head[0] |= 1 << 15;  // EOP, including when the outer taps are all zero
    i = (q - data) / 2;
    start = q;
    for (column = 0; column < 12; column++) {
        tag(DMA_CNT, column ? 3 : 4, 0);
        set_many(column ? 2 : 3, 0);
        if (!column) set(TEXFLUSH, 0);
        set(FRAMEBUF, TARGET(BETWEEN + column, 12, 0));
        set(TEX0, TEXTURE(SOURCE + column, 12, 0));
        tag(DMA_REF, i, data);
    }
    tag(DMA_RET, 0, 0);
    return start;
}

// Every step rounds down. With no more to it, pictures would come out up to 5 of 255 too dark. For 16:9, the columns are made of
// the negative of the lines, and turned back at the end: that rounds up. For 4:3 there is nothing to do but copy the columns,
// so what gets lost is added, but not to black
#define MINUS (0 | 1 << 2 | 2 << 4 | 2 << 6 | 128ull << 32)  // of ALPHA: a colour, minus what is there
#define PLUS (0 | 2 << 2 | 2 << 4 | 1 << 6 | 128ull << 32)

static void copy_columns(void)
{
    int i, y = DOWN * 16;
    sprites(12, 0);
    for (i = 0; i < 12; i++)
        sprite((120 + 60 * i) * 16, y, (180 + 60 * i) * 16, y + STRIP * 16, (60 * i + 64) * 16 + 8, 8, (60 * (i + 1) + 64) * 16 + 8, STRIP * 16 + 8);
}

static void column_strips(int wide, const int used[SCALE_STEPS])
{
    static const unsigned char lost[SCALE_METHODS] = {2, 1, 0, 3};
    u64 *data = q;
    int s, i, steps = wide ? SCALE_STEPS : 1;
    set_many(1, 0);
    set(TEXFLUSH, 0);
    for (s = 0; s < steps; s++) {
        if (s && !used[s]) continue;
        if (s) {
            // The 720:960 ratio repeats every four columns. All 15 pages
            // use the same 64 texels instead of fetching a full-width row.
            set_many(4, 0);
            set(FRAMEBUF + 1, TARGET(FRAME, 15, 0x00ffffff));
            set(TEX0 + 1, TEXTURE(WEIGHTS, 1, 1));
            set(CLAMP + 1, 0);
            set(PRIM, SPRITE | TEXTURED | SECOND);
            sprites(15, 0);
            for (i = 0; i < 15; i++)
                sprite(i * 1024, DOWN * 16, (i + 1) * 1024, (DOWN + STRIP) * 16, 8, s * 16 + 8, 1024 + 8, s * 16 + 8);
        }
        set_many(s ? 5 : 4, 0);
        set(FRAMEBUF + 1, TARGET(FRAME, 15, s ? 0xff000000 : 0));
        set(TEX0 + 1, TEXTURE(BETWEEN - 1, 13, 0));  // one page earlier, as columns can't be negative
        set(CLAMP + 1, 2 | 64ull << 4 | (64ull + HD_W - 1) << 14);
        if (s) set(ALPHA + 1, blend(scale_steps[s].op, 1));
        set(PRIM, SPRITE | TEXTURED | SECOND | (s ? BLENDED : 0));
        if (!wide) { copy_columns(); continue; }
        sprites(15, 0);
        for (i = 0; i < 15; i++) {
            int tap = 64 + scale_steps[s].tap, y = DOWN * 16;
            sprite(i * 1024, y, (i + 1) * 1024, y + STRIP * 16, (48 * i + tap) * 16 - 2, 8, (48 * (i + 1) + tap) * 16 - 2, STRIP * 16 + 8);
        }
    }
    if (wide) {
        set_many(5, 1);
        set(ALPHA + 1, MINUS);
        set(PRIM, SPRITE | BLENDED | SECOND);
        set(RGBAQ, 0x80ffffffu);
        set(XYZ2, POINT(0, DOWN * 16));
        set(XYZ2, POINT(W * 16, (DOWN + STRIP) * 16));
    } else {
        // lost - (lost - colour) is the least of the two: 0 for black. Then the picture again, on top
        if (lost[method]) {
            set_many(9, 0);
            set(ALPHA + 1, MINUS);
            set(PRIM, SPRITE | BLENDED | SECOND);
            set(RGBAQ, (u64)(lost[method] * 0x010101u) | 128u << 24);
            for (i = 0; i < 2; i++) {
                set(XYZ2, POINT(120 * 16, DOWN * 16));
                set(XYZ2, POINT(840 * 16, (DOWN + STRIP) * 16));
            }
            set(ALPHA + 1, PLUS);
            set(PRIM, SPRITE | TEXTURED | BLENDED | SECOND);
            copy_columns();
        }
        set_many(6, 1);
        set(PRIM, SPRITE | SECOND);
        set(RGBAQ, 128u << 24);
        set(XYZ2, POINT(0, DOWN * 16));
        set(XYZ2, POINT(120 * 16, (DOWN + STRIP) * 16));
        set(XYZ2, POINT(840 * 16, DOWN * 16));
        set(XYZ2, POINT(W * 16, (DOWN + STRIP) * 16));
    }
    i = (q - data) / 2;
    for (s = 0; s < STRIPS; s++) {
        columns[wide][s] = q;
        tag(DMA_CNT, wide ? 9 : 2, 0);
        set_many(wide ? 8 : 1, 0);
        if (wide) {  // the negative
            set(XYOFFSET + 1, (u64)(DOWN * 16) << 32);
            set(FRAMEBUF + 1, TARGET(BETWEEN, 12, 0));
            set(ALPHA + 1, MINUS);
            set(PRIM, SPRITE | BLENDED | SECOND);
            set(RGBAQ, 0x80ffffffu);
            set(XYZ2, POINT(0, DOWN * 16));
            set(XYZ2, POINT(HD_W * 16, (DOWN + STRIP) * 16));
        }
        set(XYOFFSET + 1, (u64)((DOWN - s * STRIP) * 16) << 32);
        tag(0, i, data);
    }
}

static void image(int page, int width, const void *from, int w, int h)  // a whole picture, from normal memory
{
    int quadwords = w * h / 4;
    tag(DMA_CNT, 6, 0);
    set_many(4, 0);
    set(BITBLTBUF, (u64)(page * 32) << 32 | (u64)width << 48);
    set(TRXPOS, 0);
    set(TRXREG, (u64)w | (u64)h << 32);
    set(TRXDIR, 0);
    *q++ = (u64)quadwords | 1 << 15 | 2ull << 58; *q++ = 0;
    tag(0, quadwords, from);
}

static void send(const u64 *chain)
{
    *R_EE_D2_QWC = 0;
    *R_EE_D2_TADR = PHYS(chain);
    *R_EE_D2_CHCR = 0x105;
}
#define SENDING() (*R_EE_D2_CHCR & 0x100)

static void build(void)
{
    int used[SCALE_STEPS] = {0};
    static u32 texture[SCALE_STEPS][64] __attribute__((aligned(64)));
    static u64 list[32] __attribute__((aligned(64)));
    int tall, is_odd, kind, strip, x, s;
    q = memory;
    for (x = 0; x < 64; x++) {
        unsigned char weight[SCALE_STEPS];
        scale_columns(weight, x, method);
        for (s = 1; s < SCALE_STEPS; s++) {
            used[s] |= weight[s];
            texture[s][x] = (u32)weight[s] << 24;
        }
    }
    column_strips(0, used);
    column_strips(1, used);
    for (tall = 0; tall < 2; tall++) for (is_odd = 0; is_odd < 2; is_odd++) for (kind = 0; kind < 3; kind++) {
        static scale_row_t rows[H];
        int height = tall ? 576 : 480;
        scale_rows(rows, height, is_odd, kind, method);
        for (strip = 0; strip < STRIPS; strip++) {
            u64 *filter = line_strip(rows + strip * STRIP, height, kind);
            // One GIF DMA per strip. Return from the shared row filter straight
            // into the chosen column pass without an interrupt between them.
            for (int wide = 0; wide < 2; wide++) {
                strips[tall][is_odd][kind][strip][wide] = q;
                tag(DMA_CALL, 0, filter);
                tag(DMA_NEXT, 0, columns[wide][strip]);
            }
        }
    }
    q = list;
    image(WEIGHTS, 1, texture, 64, SCALE_STEPS);
    FlushCache(0);
    while (SENDING());
    send(list);
    while (SENDING());
}

static void build_state(void)  // before each field
{
    static u64 list[64] __attribute__((aligned(64)));
    int c;
    q = state = list;
    tag(DMA_END, 24, 0);
    set_many(23, 1);
    set(PRMODECONT, 1);
    set(COLCLAMP, 1);
    set(TEXFLUSH, 0);
    set(XYOFFSET, 0);
    set(SCISSOR, 63ull << 16 | (u64)(STRIP - 1) << 48);
    set(SCISSOR + 1, (u64)(W - 1) << 16 | (u64)(H - 1) << 48);
    for (c = 0; c < 2; c++) {
        set(TEST + c, 3 << 16);           // always, and
        set(ZBUF + c, 500 | 1ull << 32);  // no depth
        set(TEX1 + c, 1);                 // the nearest pixel
        set(CLAMP + c, 0);
        set(0x4a + c, 0);
    }
    set(BITBLTBUF, (u64)(SOURCE * 32) << 32 | 12ull << 48);
    set(TRXREG, 16 | 16ull << 32);
    set(0x45, 0);
    set(0x49, 0);
    while (q < state + 50) set(TEXFLUSH, 0);
}

// Puts each block in its place. The last row goes first, so that less can be sent for fewer lines
static void build_upload(int n)
{
    int y, x;
    q = upload[n];
    for (y = HD_LINES / 16 - 1; y >= 0; y--)
        for (x = 0; x < HD_W / 16; x++) {
            const int last = !y && x == HD_W / 16 - 1;
            tag(DMA_CNT, 4, 0);
            set_many(2, 0);
            set(TRXPOS, (u64)(x * 16) << 32 | (u64)(y * 16) << 48);
            set(TRXDIR, 0);
            *q++ = 64 | 1 << 15 | 2ull << 58; *q++ = 0;
            tag(last ? 0 : DMA_REF, 64, picture[n] + HD_BLOCK(x * 16, y * 16));
        }
}

// Drawing. All of this runs in interrupts

static int beam(void) { return fields * BEAM_FIELD + ticks * TICK + (int)*R_EE_T1_COUNT; }

static void choose(void)  // the picture for the next field
{
    int passed = fields + 1 - target;
    target = fields + 1;
    now += 10 * passed;
    since += 10 * passed;
    if (queued == shown || !(unhurried || clock)) return;
    while (!unhurried && queued - shown > 1 && *clock - info[(shown + 1) % PICTURES].time > HD_FIELD) { shown++; late++; next = now; }
    if (now >= next) {
        const hd_picture_t *p = &info[shown % PICTURES];
        int off = unhurried ? 0 : *clock + HD_FIELD - p->time;
        if (off < -HD_FIELD) return;
        if (now - next >= 10) next = now;
        next += p->length;
        if (off > HD_FIELD) {
            next -= off / HD_FIELD * 10;
            if (next < now + 10) next = now + 10;
            if (off > 3 * HD_FIELD) late++;
        }
        if (!unhurried) {
            if (off < low) low = off;
            if (off > high) high = off;
        }
        since = 0;
        shown++;
        again = 1;
    }
}

static void work(void)
{
    const hd_picture_t *p = &info[(shown + PICTURES - 1) % PICTURES];
    int strip = step - 2;
    if (SENDING()) return;
    if (step == 0) {  // a field starts: the state of the chip
        if (stopped) { stopped = 2; return; }
        if (fields < target) return;
        choose();
        busy = 0;
        send(state);
    } else if (step == 1) {
        p = &info[(shown + PICTURES - 1) % PICTURES];
        if (!shown) { step = 0; return; }
        if (!again) { step = 2; work(); return; }
        again = 0;
        send(upload[(shown + PICTURES - 1) % PICTURES] + (HD_LINES - p->lines) / 16 * (HD_W / 16) * 12);
    } else {
        int kind = 0, is_odd = odd ^ ((target - odd_field) & 1) ^ swap;
        if (beam() < (target - 1) * BEAM_FIELD + BEAM_TOP + (strip + 1) * STRIP + 4) return;  // still on screen
        if (p->interlaced) {
            int second = p->length <= 24 ? since * 2 >= p->length : since < p->length && since / 10 & 1;
            kind = 1 + (second ^ p->bottom_first);
        }
        send(strips[p->lines > 480][is_odd][kind][strip][(int)p->wide]);
    }
    busy_since = cpu_ticks();
    step++;
}

static int on_sent(int channel)
{
    static int overtaken;
    (void)channel;
    if (step > 0) {
        busy += cpu_ticks() - busy_since;
        if (step >= 3 && beam() > target * BEAM_FIELD + BEAM_TOP + (step - 3) * STRIP) overtaken = 1;
        if (step == STRIPS + 2) {
            step = 0;
            torn += overtaken;
            overtaken = 0;
            if (busy > busy_most) busy_most = busy;
        }
        work();
    }
    ExitHandler();
    return 0;
}

static int on_tick(int cause)
{
    (void)cause;
    *R_EE_T1_MODE |= 0x400;
    if (++ticks == 16) {
        odd = *R_EE_GS_CSR >> 13 & 1;
        odd_field = fields;
    }
    if (step >= 0) work();
    ExitHandler();
    return 0;
}

static int on_vblank(int cause)
{
    (void)cause;
    fields++;
    ticks = 0;
    *R_EE_T1_COUNT = 0;
    ExitHandler();
    return 0;
}

int hd_init(void)
{
    int i;
    dma_reset();
    memory = memalign(64, LIST_WORDS * sizeof *memory);
    if (!memory) return 0;
    for (i = 0; i < PICTURES; i++) {
        picture[i] = memalign(64, HD_W * HD_LINES * 4);
        upload[i] = memalign(64, HD_W / 16 * HD_LINES / 16 * 12 * 8);
        if (!picture[i] || !upload[i]) return 0;
        memset(picture[i], 0, HD_W * HD_LINES * 4);
        build_upload(i);
    }
    build_state();
    graph_set_mode(GRAPH_MODE_INTERLACED, GRAPH_MODE_HDTV_1080I, GRAPH_MODE_FRAME, GRAPH_DISABLE);
    *R_EE_GS_SMODE2 = 3;  // interlaced, and each field is all of the frame buffer: this mode wants it said again (from gsKit)
    graph_set_bgcolor(0, 0, 0);
    build();
    // Black, before anything is shown
    static u64 black[32] __attribute__((aligned(64)));
    q = black;
    tag(DMA_END, 9, 0);
    set_many(8, 1);
    set(FRAMEBUF, TARGET(FRAME, 15, 0));
    set(PRMODECONT, 1);
    set(XYOFFSET, 0);
    set(SCISSOR, (u64)(W - 1) << 16 | (u64)(H - 1) << 48);
    set(TEST, 3 << 16);
    set(ZBUF, 500 | 1ull << 32);
    set(PRIM, SPRITE);
    set(RGBAQ, 128u << 24);
    tag(DMA_END, 3, 0);
    black[0] = 9 | 1ull << 28;
    set_many(2, 1);
    set(XYZ2, 0);
    set(XYZ2, POINT(W * 16, H * 16));
    SyncDCache(black, black + 32);
    send(black);
    while (SENDING());
    *R_EE_GS_DISPFB1 = *R_EE_GS_DISPFB2 = FRAME | 15 << 9;
    hd_move(0, 0);
    *R_EE_GS_PMODE = 1 | 1 << 1 | 1 << 2 | 1 << 5 | 0x80 << 8;  // both read circuits, half and half
    low = 1 << 30;
    high = -low;
    AddIntcHandler(INTC_VBLANK_S, on_vblank, 0);
    EnableIntc(INTC_VBLANK_S);
    *R_EE_T1_MODE = 0;
    *R_EE_T1_COUNT = 0;
    *R_EE_T1_COMP = TICK;
    AddIntcHandler(INTC_TIM1, on_tick, 0);
    AddDmacHandler(DMAC_GIF, on_sent, 0);
    EnableIntc(INTC_TIM1);
    EnableDmac(DMAC_GIF);
    step = 0;
    *R_EE_T1_MODE = 3 | 1 << 6 | 1 << 7 | 1 << 8 | 0xc00;  // counts lines, and interrupts every TICK of them
    return 1;
}

void hd_move(int dx, int dy)
{
    // Where gsKit puts it, and 9 to the left, which 720p needed on a 70012
    const u64 y = (u64)(38 + 2 * dy) << 12, size = 1ull << 23 | (u64)(W * 2 - 1) << 32 | (u64)(2 * H - 1) << 44;
    *R_EE_GS_DISPLAY1 = (u64)(227 + dx) | y | size;
    *R_EE_GS_DISPLAY2 = (u64)(228 + dx) | y | size;
}

void hd_clock(const volatile int *c) { clock = c; }
void hd_unhurried(int on) { unhurried = on; }
void hd_swap(int on) { swap = on; }

// The picture of the last field may be going out
int hd_free(void) { return queued - shown < PICTURES - (shown > 0); }
u32 *hd_next(void) { while (!hd_free()); return picture[queued % PICTURES]; }
u32 *hd_shown(void) { return picture[(queued + PICTURES - 1) % PICTURES]; }
int hd_waiting(void) { return queued - shown; }
int hd_again(void) { return again = 1; }

void hd_queue(const hd_picture_t *p)
{
    info[queued % PICTURES] = *p;
    queued++;
}

void hd_flush(void)
{
    int on = DIntr();
    queued = shown;
    next = now;
    if (on) EIntr();
}

void hd_method(int m)
{
    stopped = 1;
    while (stopped != 2);
    method = m;
    step = -1;
    build();
    step = 0;
    stopped = 0;
}

void hd_stats(hd_stats_t *s)
{
    int on = DIntr();
    s->late = late;
    s->torn = torn;
    s->busy = busy_most / 295;
    s->low = low;
    s->high = high;
    busy_most = 0;
    low = 1 << 30;
    high = -low;
    if (on) EIntr();
}

extern const u8 msx[];  // font in libdebug
void hd_text(u32 *p, int x0, int y0, int size, const char *s)
{
    int x, y;
    for (; *s && x0 + 8 * size <= HD_W; s++, x0 += 8 * size)
        for (y = 0; y < 8 * size; y++)
            for (x = 0; x < 8 * size; x++) {
                int X = x0 + x, Y = y0 + y;
                p[HD_BLOCK(X, Y) + Y % 16 * 16 + X % 16] = msx[(u8)*s * 8 + y / size] & 128 >> x / size ? 0x80f0f0f0 : 0x80000000;
            }
}
