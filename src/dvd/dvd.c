#include <stdlib.h>
#include <string.h>
#include "dvd.h"

#define SECTOR 2048
#define NO_VOBU 0x3fffffff

// Registers of the player that have a name here
enum { MENU_LANGUAGE, AUDIO, SUBTITLE, ANGLE, TITLE, VTS_TITLE, TITLE_PGCN, CHAPTER, BUTTON, TIMER, TIMER_PGCN, KARAOKE,
       COUNTRY, PARENTAL, VIDEO_MODE, AUDIO_CAPS, AUDIO_LANGUAGE, AUDIO_EXT, SUBTITLE_LANGUAGE, SUBTITLE_EXT, REGION };

// Links: the numbers of LinkSubIns as they are on the disc, and the others from 32 on
enum { SAME = 0, TOP_CELL, NEXT_CELL, PREV_CELL, TOP_PG = 5, NEXT_PG, PREV_PG, TOP_PGC = 9, NEXT_PGC, PREV_PGC, UP_PGC, TAIL_PGC,
       RESUME = 16, LINK_PGCN = 32, LINK_PTT, LINK_PG, LINK_CELL, EXIT, JUMP_TITLE, JUMP_VTS_TITLE, JUMP_VTS_PTT,
       JUMP_FIRST, JUMP_VMGM_MENU, JUMP_VTSM, JUMP_VMGM_PGCN, CALL_FIRST, CALL_VMGM_MENU, CALL_VTSM, CALL_VMGM_PGCN };

unsigned dvd_be32(const u8_t *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
unsigned dvd_be16(const u8_t *p) { return p[0] << 8 | p[1]; }
#define be32 dvd_be32
#define be16 dvd_be16

// ---- Commands: 8 bytes each. Bits are counted from the end, as in every description of them

static int bits(const u8_t *c, int high, int count)
{
    unsigned long long v = (unsigned long long)be32(c) << 32 | be32(c + 4);
    return v >> (high - count + 1) & ((1u << count) - 1);
}

static int reg(dvd_t *d, int n)
{
    if (n & 0x80) return (n & 31) < 24 ? d->sprm[n & 31] : 0;
    return d->gprm[n & 15];
}

static int value(dvd_t *d, const u8_t *c, int immediate, int high) { return immediate ? bits(c, high, 16) : reg(d, bits(c, high - 8, 8)); }

static int compare(int op, int a, int b)
{
    switch (op) {
    case 1: return (a & b) != 0;
    case 2: return a == b;
    case 3: return a != b;
    case 4: return a >= b;
    case 5: return a > b;
    case 6: return a <= b;
    case 7: return a < b;
    }
    return 1;
}

static void set(dvd_t *d, int op, int to, int other, int v)
{
    int a = d->gprm[to];
    switch (op) {
    case 1: a = v; break;
    case 2: d->gprm[other] = a; a = v; break;
    case 3: a += v; if (a > 0xffff) a = 0xffff; break;
    case 4: a -= v; if (a < 0) a = 0; break;
    case 5: a = (unsigned)a * v > 0xffff ? 0xffff : a * v; break;
    case 6: a = v ? a / v : 0xffff; break;
    case 7: a = v ? a % v : 0xffff; break;
    case 8: a = v ? rand() % v + 1 : 0; break;
    case 9: a &= v; break;
    case 10: a |= v; break;
    case 11: a ^= v; break;
    }
    d->gprm[to] = a;
}

static int sub_link(const u8_t *c, dvd_link_t *l)
{
    l->type = bits(c, 4, 5);
    l->button = bits(c, 15, 6);
    return l->type <= RESUME && 0x13eef >> l->type & 1;  // the others mean nothing
}

static int plain_link(const u8_t *c, dvd_link_t *l)
{
    l->button = bits(c, 15, 6);
    switch (bits(c, 51, 4)) {
    case 1: return sub_link(c, l);
    case 4: l->type = LINK_PGCN; l->a = bits(c, 14, 15); l->button = 0; return 1;
    case 5: l->type = LINK_PTT; l->a = bits(c, 9, 10); return 1;
    case 6: l->type = LINK_PG; l->a = bits(c, 6, 7); return 1;
    case 7: l->type = LINK_CELL; l->a = bits(c, 7, 8); return 1;
    }
    return 0;
}

static int jump(const u8_t *c, dvd_link_t *l)
{
    int call = bits(c, 51, 4) == 8;
    l->button = 0;
    switch (bits(c, 51, 4)) {
    case 1: l->type = EXIT; return 1;
    case 2: l->type = JUMP_TITLE; l->a = bits(c, 22, 7); return 1;
    case 3: l->type = JUMP_VTS_TITLE; l->a = bits(c, 22, 7); return 1;
    case 5: l->type = JUMP_VTS_PTT; l->a = bits(c, 22, 7); l->b = bits(c, 41, 10); return 1;
    case 6:
    case 8:
        l->b = bits(c, 31, 8);  // the cell to come back to, or the title set
        switch (bits(c, 23, 2)) {
        case 0: l->type = call ? CALL_FIRST : JUMP_FIRST; return 1;
        case 1: l->type = call ? CALL_VMGM_MENU : JUMP_VMGM_MENU; l->a = bits(c, 19, 4); return 1;
        case 2: l->type = call ? CALL_VTSM : JUMP_VTSM; l->a = bits(c, 19, 4); l->button = call ? 0 : bits(c, 39, 8); return 1;
        case 3: l->type = call ? CALL_VMGM_PGCN : JUMP_VMGM_PGCN; l->a = bits(c, 46, 15); return 1;
        }
    }
    return 0;
}

// SetSTN and its family
static void set_system(dvd_t *d, const u8_t *c)
{
    int i, v = value(d, c, bits(c, 60, 1), 47);
    switch (bits(c, 59, 4)) {
    case 1:
        for (i = 1; i <= 3; i++) {
            int b = c[2 + i];
            if (b & 0x80) d->sprm[AUDIO + i - 1] = bits(c, 60, 1) ? b & 0x7f : d->gprm[b & 15];
        }
        break;
    case 2: d->sprm[TIMER] = v; d->sprm[TIMER_PGCN] = bits(c, 30, 15); break;
    case 3:
        i = bits(c, 19, 4);
        d->counter = (d->counter & ~(1 << i)) | bits(c, 23, 1) << i;
        d->gprm[i] = v;
        break;
    case 6: d->sprm[BUTTON] = value(d, c, bits(c, 60, 1), 31); break;
    }
}

// Runs a list of commands. 1: it ended with a link
int dvd_command(dvd_t *d, const u8_t *commands, int count, dvd_link_t *l)
{
    int line = 0, steps;
    for (steps = 0; line < count && steps < 100000; steps++) {
        const u8_t *c = commands + 8 * line++;
        int type = c[0] >> 5, op = bits(c, 54, 3), immediate = bits(c, 60, 1), ok = 1;
        if (type < 2 && !(type == 1 && immediate))
            ok = compare(op, reg(d, bits(c, 39, 8)), value(d, c, bits(c, 55, 1), 31));
        else if (type < 3)
            ok = compare(op, reg(d, bits(c, 15, 8)), reg(d, bits(c, 7, 8)));
        else if (type == 3)
            ok = compare(op, reg(d, bits(c, 47, 8)), value(d, c, bits(c, 55, 1), 15));
        switch (type) {
        case 0:
            if (!ok) break;
            switch (bits(c, 51, 4)) {
            case 1: line = bits(c, 7, 8) - 1; if (line < 0) line = 0; break;
            case 2: return 0;
            case 3: d->sprm[PARENTAL] = bits(c, 11, 4); line = bits(c, 7, 8) - 1; if (line < 0) line = 0; break;  // no parental control: always granted
            }
            break;
        case 1:
            if (ok && (immediate ? jump(c, l) : plain_link(c, l))) return 1;
            break;
        case 2:
            if (!ok) break;
            set_system(d, c);
            if (plain_link(c, l)) return 1;
            break;
        case 3:
            if (!ok) break;
            set(d, bits(c, 59, 4), bits(c, 35, 4), bits(c, 19, 4), value(d, c, immediate, 31));
            if (plain_link(c, l)) return 1;
            break;
        case 4:
            set(d, bits(c, 59, 4), bits(c, 51, 4), bits(c, 35, 4), value(d, c, immediate, 47));
            if (compare(op, d->gprm[bits(c, 51, 4)], value(d, c, bits(c, 55, 1), 31)) && sub_link(c, l)) return 1;
            break;
        case 5:
        case 6:
            if (immediate) ok = compare(op, reg(d, bits(c, 31, 8)), reg(d, bits(c, 23, 8)));
            else ok = compare(op, reg(d, bits(c, 39, 8)), value(d, c, bits(c, 55, 1), 31));
            if (ok) set(d, bits(c, 59, 4), bits(c, 51, 4), bits(c, 43, 4), immediate ? bits(c, 47, 16) : reg(d, bits(c, 47, 8)));
            if ((ok || type == 6) && sub_link(c, l)) return 1;
            break;
        }
    }
    return 0;
}

// ---- What is on the disc

static u8_t *load(dvd_t *d, int n)  // the .IFO of a title set, or of the disc if n is 0
{
    unsigned sectors = (d->ifo_size[n] + SECTOR - 1) / SECTOR;
    u8_t *p;
    if (!sectors || sectors > 2048 || !(p = malloc((sectors + 1) * SECTOR))) return NULL;
    memset(p + sectors * SECTOR, 0, SECTOR);
    if (d->read(d->arg, d->ifo_lbn[n], sectors, p) && !memcmp(p, n ? "DVDVIDEO-VTS" : "DVDVIDEO-VMG", 12)) return p;
    free(p);
    return NULL;
}

static int use_vts(dvd_t *d, int n)
{
    if (n < 1 || n > 99) return 0;
    if (d->vts_loaded != n) {
        u8_t *p = load(d, n);
        if (!p) return 0;
        free(d->vts_ifo);
        d->vts_ifo = p;
        d->vts_loaded = n;
    }
    d->vts = n;
    return 1;
}

static const u8_t *table(const u8_t *ifo, int at) { return ifo && be32(ifo + at) ? ifo + be32(ifo + at) * SECTOR : NULL; }

// The programme chains of the domain that we are in
static const u8_t *chains(dvd_t *d)
{
    const u8_t *t, *unit;
    int i, n;
    if (d->domain == DVD_TITLE) return table(d->vts_ifo, 0xcc);
    t = table(d->domain == DVD_VMGM ? d->vmg : d->vts_ifo, d->domain == DVD_VMGM ? 0xc8 : 0xd0);
    if (!t || !(n = be16(t))) return NULL;
    for (unit = t + 8, i = 0; i < n; i++)
        if (be16(t + 8 + 8 * i) == d->sprm[MENU_LANGUAGE]) unit = t + 8 + 8 * i;
    return t + be32(unit + 4);
}

static int menu_pgcn(dvd_t *d, int menu)
{
    const u8_t *t = chains(d);
    int i, n = t ? be16(t) : 0;
    for (i = 1; i <= n; i++) if (t[8 * i] == (0x80 | menu)) return i;
    return 0;
}

static int use_pgc(dvd_t *d, int pgcn)
{
    const u8_t *t = chains(d);
    if (!t || pgcn < 1 || pgcn > (int)be16(t)) return 0;
    d->pgcn = pgcn;
    d->pgc = t + be32(t + 8 * pgcn + 4);
    if (d->domain == DVD_TITLE) d->sprm[TITLE_PGCN] = pgcn;
    return 1;
}

static const u8_t *cell_info(dvd_t *d, int cell) { return d->pgc + be16(d->pgc + 0xe8) + 24 * (cell - 1); }
static int programs(dvd_t *d) { return d->pgc[2]; }
static int cells(dvd_t *d) { return d->pgc[3]; }
static int first_cell(dvd_t *d, int pg) { return d->pgc[be16(d->pgc + 0xe6) + pg - 1]; }

static int run(dvd_t *d, int which, int only, dvd_link_t *l)  // 0: before, 1: after, 2: of a cell
{
    const u8_t *t = d->pgc + be16(d->pgc + 0xe4);
    int before, after, count;
    if (t == d->pgc) return 0;
    before = be16(t);
    after = be16(t + 2);
    count = be16(t + 4);
    if (which == 0) return dvd_command(d, t + 8, before, l);
    if (which == 1) return dvd_command(d, t + 8 + 8 * before, after, l);
    if (only < 1 || only > count) return 0;
    return dvd_command(d, t + 8 + 8 * (before + after + only - 1), 1, l);
}

// Chapters of a title in this title set
static const u8_t *chapter_list(dvd_t *d, int title, int *count)
{
    const u8_t *t = table(d->vts_ifo, 0xc8), *p;
    unsigned end;
    *count = 0;
    if (!t || title < 1 || title > (int)be16(t)) return NULL;
    p = t + be32(t + 4 + 4 * title);
    end = title < (int)be16(t) ? be32(t + 8 + 4 * title) : be32(t + 4) + 1;
    *count = (end - be32(t + 4 + 4 * title)) / 4;
    return p;
}

static void find_chapter(dvd_t *d)
{
    int i, count;
    const u8_t *p;
    if (d->domain != DVD_TITLE || !(p = chapter_list(d, d->sprm[VTS_TITLE], &count))) return;
    for (i = count; i > 0; i--)
        if ((int)be16(p + 4 * i - 4) == d->pgcn && (int)be16(p + 4 * i - 2) <= d->pg) { d->sprm[CHAPTER] = i; return; }
}

// ---- From one place to the next

enum { STOP, PLAY };
static int follow(dvd_t *d, dvd_link_t l);

static unsigned vob_start(dvd_t *d)
{
    if (d->domain == DVD_TITLE) return d->ifo_lbn[d->vts] + be32(d->vts_ifo + 0xc4);
    if (d->domain == DVD_VTSM) return d->ifo_lbn[d->vts] + be32(d->vts_ifo + 0xc0);
    return d->ifo_lbn[0] + be32(d->vmg + 0xc0);
}

static int stop(dvd_t *d)
{
    d->ended = 1;
    return STOP;
}

static int play_cell(dvd_t *d)
{
    int pg;
    const u8_t *c;
    if (d->cell < 1 || d->cell > cells(d)) return stop(d);
    c = cell_info(d, d->cell);
    d->angle_cell = 0;
    if (c[0] >> 6 == 1) {  // the first of several angles
        int n = d->sprm[ANGLE] - 1;
        while (n-- > 0 && d->cell < cells(d) && cell_info(d, d->cell + 1)[0] >> 6 > 1) d->cell++;
        c = cell_info(d, d->cell);
    }
    for (pg = programs(d); pg > 1 && first_cell(d, pg) > d->cell; pg--);
    d->pg = pg;
    find_chapter(d);
    d->vobu = d->next_vobu = vob_start(d) + be32(c + 8);
    d->need_nav = 1;
    d->waiting = 0;
    return PLAY;
}

static int after_pgc(dvd_t *d)
{
    dvd_link_t l = {0};
    int next;
    if (run(d, 1, 0, &l)) return follow(d, l);
    next = be16(d->pgc + 0x9c);
    if (!next) return stop(d);
    l.type = LINK_PGCN;
    l.a = next;
    return follow(d, l);
}

static int play_pg(dvd_t *d, int pg)
{
    if (!cells(d) || !programs(d) || pg > programs(d)) return after_pgc(d);
    d->pg = pg < 1 ? 1 : pg;
    d->cell = first_cell(d, d->pg);
    return play_cell(d);
}

static int depth;  // of links that lead to links without anything to play in between

static int play_pgc(dvd_t *d, int pg)
{
    dvd_link_t l = {0};
    if (run(d, 0, 0, &l)) return follow(d, l);
    return play_pg(d, pg);
}

static int next_cell(dvd_t *d)
{
    int n = d->cell;
    if (cell_info(d, n)[0] >> 6) while (n < cells(d) && cell_info(d, n)[0] >> 6 != 3) n++;  // past the other angles
    if (n >= cells(d)) return after_pgc(d);
    d->cell = n + 1;
    return play_cell(d);
}

static int play_title(dvd_t *d, int title, int chapter)  // of this title set
{
    int count, i, n;
    const u8_t *p = chapter_list(d, title, &count), *t = table(d->vmg, 0xc4);
    if (!p || chapter < 1 || chapter > count) return stop(d);
    d->domain = DVD_TITLE;
    d->sprm[VTS_TITLE] = title;
    for (i = 0, n = t ? be16(t) : 0; i < n; i++)
        if (t[8 + 12 * i + 6] == d->vts && t[8 + 12 * i + 7] == title) d->sprm[TITLE] = i + 1;
    if (!use_pgc(d, be16(p + 4 * chapter - 4))) return stop(d);
    d->sprm[CHAPTER] = chapter;
    return play_pgc(d, be16(p + 4 * chapter - 2));
}

static void remember(dvd_t *d, int cell, unsigned lbn)
{
    if (d->domain != DVD_TITLE) return;
    d->resume.valid = 1;
    d->resume.vts = d->vts;
    d->resume.pgcn = d->pgcn;
    d->resume.cell = cell ? cell : d->cell;
    d->resume.lbn = cell ? 0 : lbn;
    memcpy(d->resume.sprm, d->sprm + TITLE, sizeof d->resume.sprm);
}

static int play_menu(dvd_t *d, int domain, int pgcn)
{
    d->domain = domain;
    return use_pgc(d, pgcn) ? play_pgc(d, 1) : stop(d);
}

static int resume(dvd_t *d)
{
    unsigned lbn = d->resume.lbn;
    int result;
    if (!d->resume.valid || !use_vts(d, d->resume.vts)) return stop(d);
    d->domain = DVD_TITLE;
    memcpy(d->sprm + TITLE, d->resume.sprm, sizeof d->resume.sprm);
    if (!use_pgc(d, d->resume.pgcn)) return stop(d);
    d->resume.valid = 0;
    d->cell = d->resume.cell;
    result = play_cell(d);
    if (result == PLAY && lbn) d->vobu = d->next_vobu = lbn;
    return result;
}

static int follow(dvd_t *d, dvd_link_t l)
{
    int result = STOP, n, button = l.button;
    if (++depth > 1000) { depth--; return stop(d); }  // a disc that goes round in circles
    if (l.type >= CALL_FIRST) remember(d, l.b, 0);
    else if (l.type < JUMP_TITLE && button) d->sprm[BUTTON] = button << 10;
    switch (l.type) {
    case SAME: d->cell = d->cell; result = next_cell(d); break;
    case TOP_CELL: result = play_cell(d); break;
    case NEXT_CELL: result = next_cell(d); break;
    case PREV_CELL: if (d->cell > 1) d->cell--; result = play_cell(d); break;
    case TOP_PG: result = play_pg(d, d->pg); break;
    case NEXT_PG: result = play_pg(d, d->pg + 1); break;
    case PREV_PG: result = play_pg(d, d->pg > 1 ? d->pg - 1 : 1); break;
    case TOP_PGC: result = play_pgc(d, 1); break;
    case NEXT_PGC: n = be16(d->pgc + 0x9c); result = use_pgc(d, n) ? play_pgc(d, 1) : stop(d); break;
    case PREV_PGC: n = be16(d->pgc + 0x9e); result = use_pgc(d, n) ? play_pgc(d, 1) : stop(d); break;
    case UP_PGC: n = be16(d->pgc + 0xa0); result = use_pgc(d, n) ? play_pgc(d, 1) : stop(d); break;
    case TAIL_PGC: result = after_pgc(d); break;
    case RESUME: result = resume(d); break;
    case LINK_PGCN: result = use_pgc(d, l.a) ? play_pgc(d, 1) : stop(d); break;
    case LINK_PTT: result = play_title(d, d->sprm[VTS_TITLE], l.a); break;
    case LINK_PG: result = play_pg(d, l.a); break;
    case LINK_CELL: d->cell = l.a; result = play_cell(d); break;
    case JUMP_TITLE: {
        const u8_t *t = table(d->vmg, 0xc4);
        if (!t || l.a < 1 || l.a > (int)be16(t) || !use_vts(d, t[8 + 12 * (l.a - 1) + 6])) { result = stop(d); break; }
        d->sprm[TITLE] = l.a;
        result = play_title(d, t[8 + 12 * (l.a - 1) + 7], 1);
        break;
    }
    case JUMP_VTS_TITLE: result = play_title(d, l.a, 1); break;
    case JUMP_VTS_PTT: result = play_title(d, l.a, l.b); break;
    case JUMP_FIRST:
    case CALL_FIRST:
        d->domain = DVD_FIRST;
        n = be32(d->vmg + 0x84);
        if (n) { d->pgc = d->vmg + n; result = play_pgc(d, 1); }
        else { l.type = JUMP_TITLE; l.a = 1; result = follow(d, l); }
        break;
    case JUMP_VMGM_MENU:
    case CALL_VMGM_MENU: d->domain = DVD_VMGM; result = play_menu(d, DVD_VMGM, menu_pgcn(d, l.a)); break;
    case JUMP_VMGM_PGCN:
    case CALL_VMGM_PGCN: result = play_menu(d, DVD_VMGM, l.a); break;
    case JUMP_VTSM:
        if (l.b && !use_vts(d, l.b)) { result = stop(d); break; }
        if (l.button) d->sprm[VTS_TITLE] = l.button;
        // fall through
    case CALL_VTSM: d->domain = DVD_VTSM; result = play_menu(d, DVD_VTSM, menu_pgcn(d, l.a)); break;
    default: result = stop(d);
    }
    depth--;
    return result;
}

static void leave(dvd_t *d, dvd_link_t l)
{
    d->still = 0;
    d->waiting = 0;
    depth = 0;
    follow(d, l);
}

// ---- For the player

static int name_is(const u8_t *entry, const char *name)
{
    int n = strlen(name);
    return entry[32] >= n && !memcmp(entry + 33, name, n) && (entry[32] == n || entry[33 + n] == ';' || entry[33 + n] == '.');
}

int dvd_open(dvd_t *d)
{
    static u8_t s[SECTOR];
    unsigned dir, size, at, sector;
    dvd_link_t first = {JUMP_FIRST, 0, 0, 0};
    int pass;
    if (!d->read(d->arg, 16, 1, s) || memcmp(s + 1, "CD001", 5)) return 0;
    dir = be32(s + 156 + 6);
    size = be32(s + 156 + 14);
    for (pass = 0; pass < 2; pass++) {  // the root, then VIDEO_TS
        unsigned found = 0, found_size = 0;
        for (sector = 0; sector < (size + SECTOR - 1) / SECTOR && sector < 64; sector++) {
            if (!d->read(d->arg, dir + sector, 1, s)) return 0;
            for (at = 0; at + 34 <= SECTOR && s[at] >= 34 && at + s[at] <= SECTOR; at += s[at]) {
                const u8_t *e = s + at;
                int n = -1;
                if (!pass) {
                    if (name_is(e, "VIDEO_TS")) { found = be32(e + 6); found_size = be32(e + 14); }
                    continue;
                }
                if (name_is(e, "VIDEO_TS.IFO")) n = 0;
                else if (e[32] >= 12 && !memcmp(e + 33, "VTS_", 4) && !memcmp(e + 39, "_0.IFO", 6)) n = (e[37] - '0') * 10 + e[38] - '0';
                if (n >= 0 && n < 100) { d->ifo_lbn[n] = be32(e + 6); d->ifo_size[n] = be32(e + 14); }
                n = -1;
                if (name_is(e, "VIDEO_TS.VOB")) n = 0;
                else if (e[32] >= 12 && !memcmp(e + 33, "VTS_", 4) && e[39] == '_' && e[40] >= '0' && e[40] <= '9' && !memcmp(e + 41, ".VOB", 4))
                    n = ((e[37] - '0') * 10 + e[38] - '0') | (e[40] > '0') << 8;
                if (n >= 0 && (n & 255) < 100 && be32(e + 14)) {
                    unsigned first = be32(e + 6), end = first + (be32(e + 14) + SECTOR - 1) / SECTOR, *at = &d->vob_end[n >> 8][n & 255];
                    unsigned *from = &d->vob_first[n >> 8][n & 255];
                    if (end > *at) *at = end;
                    if (!*from || first < *from) *from = first;
                }
            }
        }
        if (!pass && !(dir = found)) return 0;
        if (!pass) size = found_size;
    }
    if (!(d->vmg = load(d, 0))) return 0;
    d->sprm[MENU_LANGUAGE] = d->sprm[AUDIO_LANGUAGE] = d->sprm[SUBTITLE_LANGUAGE] = 'p' << 8 | 't';
    d->sprm[AUDIO] = 15;
    d->sprm[SUBTITLE] = 62;
    d->sprm[ANGLE] = d->sprm[TITLE] = d->sprm[VTS_TITLE] = d->sprm[CHAPTER] = 1;
    d->sprm[BUTTON] = 1 << 10;
    d->sprm[COUNTRY] = 'B' << 8 | 'R';
    d->sprm[PARENTAL] = 15;
    d->sprm[VIDEO_MODE] = 3 << 10;      // a 16:9 screen
    d->sprm[AUDIO_CAPS] = 0x7cfc;       // everything
    d->sprm[REGION] = 0xff;             // region free: every region bit set
    leave(d, first);
    return 1;
}

void dvd_close(dvd_t *d)
{
    free(d->vmg);
    free(d->vts_ifo);
}

dvd_event_t dvd_next(dvd_t *d)
{
    for (;;) {
        const u8_t *c;
        if (d->waiting) return DVD_WAIT;
        if (d->ended) return DVD_STOP;
        if (d->need_nav) { d->lbn = d->next_vobu; return DVD_SECTOR; }
        if (d->lbn < d->vobu_end) { d->lbn++; return DVD_SECTOR; }
        c = cell_info(d, d->cell);
        if (d->next_vobu != NO_VOBU) {
            if (c[1] & 0x80) { d->still = 255; d->waiting = 1; continue; }  // every VOBU is a still picture
            d->need_nav = 1;
            continue;
        }
        // The end of the cell. What follows may depend on when it is over, unless it is just the next cell
        d->still = c[2];
        if (!c[2] && !c[3] && d->cell < cells(d) && !(c[0] >> 6)) { d->cell++; play_cell(d); continue; }
        if (d->cell >= cells(d) && !d->still) d->still = d->pgc[0xa2];
        d->waiting = 1;
    }
}

void dvd_nav(dvd_t *d, const u8_t *s)
{
    const u8_t *dsi = s + 0x407;
    unsigned next = be32(dsi + 0x13a), last = vob_start(d) + be32(cell_info(d, d->cell) + 20);
    d->need_nav = 0;
    d->vobu = d->lbn;
    d->vobu_end = d->lbn + be32(dsi + 8);
    if (d->vobu_end > last) d->vobu_end = last;  // damaged, or not a nav sector
    d->next_vobu = (next & NO_VOBU) != NO_VOBU ? d->lbn + (next & NO_VOBU) : NO_VOBU;
    if (d->next_vobu != NO_VOBU && (d->next_vobu > last || d->next_vobu <= d->lbn)) d->next_vobu = NO_VOBU;
}

void dvd_continue(dvd_t *d)
{
    dvd_link_t l = {0};
    d->waiting = d->still = 0;
    if (d->next_vobu != NO_VOBU) { d->need_nav = 1; return; }
    depth = 0;
    if (run(d, 2, cell_info(d, d->cell)[3], &l)) follow(d, l);
    else next_cell(d);
}

void dvd_second(dvd_t *d)
{
    int i;
    for (i = 0; i < 16; i++) if (d->counter >> i & 1) d->gprm[i]++;
    if (d->sprm[TIMER] && !--d->sprm[TIMER] && d->sprm[TIMER_PGCN]) {
        dvd_link_t l = {LINK_PGCN, d->sprm[TIMER_PGCN], 0, 0};
        leave(d, l);
        d->jumped = 1;
    }
}

int dvd_is_nav(const u8_t *s) { return !be16(s) && be16(s + 2) == 0x1ba && be32(s + 0x26) == 0x1bf && !s[0x2c] && be32(s + 0x400) == 0x1bf && s[0x406] == 1; }

int dvd_part(const dvd_t *d, unsigned *first, unsigned *end)
{
    int title = d->domain == DVD_TITLE, vts = d->domain == DVD_VTSM || title ? d->vts : 0;
    *first = d->vob_first[title][vts];
    *end = d->vob_end[title][vts];
    if (d->lbn < *first || d->lbn >= *end) *first = 0, *end = ~0u;  // not in the file list: only the disc's ends stop the search
    return vts ? 2 * vts + title : 0;
}

int dvd_scrambled(const u8_t *s)
{
    int at = 14 + (s[13] & 7);
    return be32(s) == 0x1ba && !s[at] && !s[at + 1] && s[at + 2] == 1 && (s[at + 3] == 0xbd || (s[at + 3] & 0xe0) == 0xc0 || (s[at + 3] & 0xf0) == 0xe0)
        && (s[at + 6] & 0xc0) == 0x80 && s[at + 6] & 0x30;
}

int dvd_menu(dvd_t *d, int menu)
{
    dvd_link_t l = {menu == DVD_MENU_TITLE ? CALL_VMGM_MENU : CALL_VTSM, menu, 0, 0};
    int domain = d->domain, there;
    if (domain == DVD_FIRST) return 0;
    if (domain != DVD_TITLE) {
        if (!d->resume.valid) return 0;
        l.type = RESUME;
    } else {
        d->domain = menu == DVD_MENU_TITLE ? DVD_VMGM : DVD_VTSM;
        there = menu_pgcn(d, menu);
        d->domain = domain;
        if (!there) return 0;
        remember(d, 0, d->vobu);
        l.type = l.type == CALL_VTSM ? JUMP_VTSM : JUMP_VMGM_MENU;
    }
    leave(d, l);
    return 1;
}

int dvd_chapter(dvd_t *d, int by)
{
    dvd_link_t l = {JUMP_VTS_PTT, d->sprm[VTS_TITLE], d->sprm[CHAPTER] + by, 0};
    int count;
    if (d->domain != DVD_TITLE || !chapter_list(d, l.a, &count)) return 0;
    if (l.b < 1) l.b = 1;
    if (l.b > count) return 0;
    leave(d, l);
    return 1;
}

int dvd_skip(dvd_t *d, const u8_t *nav, int seconds)
{
    static const int entry[][2] = {{10, 1 + 3}, {60, 1 + 1}, {-10, 22 + 15}, {-60, 22 + 17}};  // in the table of the nav sector
    unsigned i, by;
    if (d->domain != DVD_TITLE || !nav) return 0;
    for (i = 0; i < 4 && entry[i][0] != seconds; i++);
    if (i == 4) return 0;
    by = be32(nav + 0x407 + 0xea + 4 * entry[i][1]) & NO_VOBU;
    if (by == NO_VOBU || !by) return seconds > 0 ? dvd_chapter(d, 1) : dvd_chapter(d, 0);
    i = be32(nav + 0x407 + 4);  // where this sector is, inside its VOB file
    if (seconds > 0) i += by;
    else i = i > by ? i - by : 0;
    d->next_vobu = vob_start(d) + i;
    d->need_nav = 1;
    d->waiting = d->still = 0;
    {
        int c;
        for (c = 1; c <= cells(d); c++) {
            const u8_t *p = cell_info(d, c);
            if (i >= be32(p + 8) && i <= be32(p + 20)) { d->cell = c; break; }
        }
    }
    return 1;
}

// ---- Buttons

#define HLI(nav) ((nav) + 0x2d + 0x60)

static int button_count(const u8_t *nav) { return nav && be16(HLI(nav)) & 3 ? HLI(nav)[0x11] & 63 : 0; }

static const u8_t *button(const u8_t *nav, int n)  // on discs with buttons for several shapes of screen, those for 16:9
{
    const u8_t *h = HLI(nav);
    int mode = be16(h + 14), groups = mode >> 12 & 3, g;
    static const int shift[] = {8, 4, 0};
    for (g = 0; groups > 1 && g < groups; g++)
        if (!(mode >> shift[g] & 6)) return h + 0x2e + 18 * (g * (36 / groups) + n - 1);
    return h + 0x2e + 18 * (n - 1);
}

int dvd_new_buttons(dvd_t *d, const u8_t *nav)
{
    int count = button_count(nav), n = d->sprm[BUTTON] >> 10;
    if (!count) return 0;
    if ((be16(HLI(nav)) & 3) == 1 && HLI(nav)[0x14] & 63) n = HLI(nav)[0x14] & 63;
    if (n < 1) n = 1;
    if (n > count) n = count;
    d->sprm[BUTTON] = n << 10;
    return 0;
}

int dvd_buttons(dvd_t *d, const u8_t *nav, dvd_buttons_t *b, int activated)
{
    const u8_t *p;
    int group;
    if (!(b->count = button_count(nav))) return 0;
    b->selected = d->sprm[BUTTON] >> 10;
    if (b->selected < 1 || b->selected > b->count) return 0;
    p = button(nav, b->selected);
    group = p[0] >> 6;
    b->x0 = (p[0] & 63) << 4 | p[1] >> 4;
    b->x1 = (p[1] & 3) << 8 | p[2];
    b->y0 = (p[3] & 63) << 4 | p[4] >> 4;
    b->y1 = (p[4] & 3) << 8 | p[5];
    b->colours[0] = b->colours[1] = 0;
    if (group) {
        const u8_t *c = HLI(nav) + 0x16 + 8 * (group - 1) + 4 * activated;
        b->colours[0] = be16(c);
        b->colours[1] = be16(c + 2);
    }
    return 1;
}

int dvd_activate(dvd_t *d, const u8_t *nav)
{
    dvd_link_t l = {0};
    int n = d->sprm[BUTTON] >> 10;
    if (!button_count(nav) || n < 1 || n > button_count(nav)) return 0;
    if (!dvd_command(d, button(nav, n) + 10, 1, &l)) return 0;
    if (l.type == SAME) return 0;
    if (l.type >= CALL_FIRST && !l.b) { remember(d, 0, d->vobu); l.type -= CALL_FIRST - JUMP_FIRST; l.b = 0; }
    leave(d, l);
    return 1;
}

int dvd_move(dvd_t *d, const u8_t *nav, int direction)
{
    int n = d->sprm[BUTTON] >> 10, to;
    if (!button_count(nav) || n < 1 || n > button_count(nav)) return 0;
    to = button(nav, n)[6 + direction] & 63;
    if (!to || to > button_count(nav) || to == n) return 0;
    d->sprm[BUTTON] = to << 10;
    return (button(nav, to)[3] >> 6) == 1 ? 2 : 1;
}

// ---- Streams

static const u8_t *attributes(dvd_t *d) { return d->domain == DVD_TITLE ? d->vts_ifo + 0x200 : d->domain == DVD_VTSM ? d->vts_ifo + 0x100 : d->vmg + 0x100; }

int dvd_wide(dvd_t *d) { return (attributes(d)[0] >> 2 & 3) == 3; }
int dvd_audio_count(dvd_t *d) { return attributes(d)[3] & 15; }
int dvd_subtitle_count(dvd_t *d) { return attributes(d)[0x55] & 63; }

const char *dvd_language(dvd_t *d, int subtitle, int n)
{
    static char s[3];
    const u8_t *p = attributes(d) + (subtitle ? 0x56 + 6 * n : 4 + 8 * n) + 2;
    s[0] = p[0] >= 'a' && p[0] <= 'z' ? p[0] : '-';
    s[1] = p[1] >= 'a' && p[1] <= 'z' ? p[1] : '-';
    return s;
}

static int audio_there(dvd_t *d, int n) { return n < 8 && d->pgc[0x0c + 2 * n] & 0x80; }
static int subtitle_there(dvd_t *d, int n) { return n < 32 && d->pgc[0x1c + 4 * n] & 0x80; }

int dvd_audio_stream(dvd_t *d)
{
    int n = d->sprm[AUDIO], i;
    if (d->domain != DVD_TITLE) n = 0;
    if (!audio_there(d, n)) {
        for (i = 0; i < 8 && !audio_there(d, i); i++);
        if (i == 8) return -1;
        n = i;
    }
    return (d->pgc[0x0c + 2 * n] & 7) | (attributes(d)[4 + 8 * n] >> 5) << 8;  // with the kind of sound: 0 AC-3, 2 and 3 MPEG, 4 LPCM, 6 DTS
}

int dvd_subtitle_stream(dvd_t *d, int *on)
{
    int n = d->sprm[SUBTITLE] & 63;
    *on = d->sprm[SUBTITLE] >> 6 & 1;
    if (d->domain != DVD_TITLE) { n = 0; *on = 1; }
    if (!subtitle_there(d, n)) {
        for (n = 0; n < 32 && !subtitle_there(d, n); n++);
        if (n == 32) return -1;
    }
    return d->pgc[0x1c + 4 * n + (dvd_wide(d) ? 1 : 0)] & 31;
}

const u8_t *dvd_palette(dvd_t *d) { return d->pgc + 0xa4; }

int dvd_next_audio(dvd_t *d)
{
    int i, n = d->sprm[AUDIO];
    if (d->domain != DVD_TITLE) return -1;
    if (!audio_there(d, n)) for (n = 0; n < 7 && !audio_there(d, n); n++);
    for (i = 1; i <= 8; i++) if (audio_there(d, (n + i) % 8)) return d->sprm[AUDIO] = (n + i) % 8;
    return -1;
}

int dvd_next_subtitle(dvd_t *d)  // and after the last one: none
{
    int n = d->sprm[SUBTITLE] & 64 ? (d->sprm[SUBTITLE] & 63) + 1 : 0;
    if (d->domain != DVD_TITLE) return -1;
    for (; n < 32; n++) if (subtitle_there(d, n)) { d->sprm[SUBTITLE] = 64 | n; return n; }
    d->sprm[SUBTITLE] = 62;
    return -1;
}

void dvd_angle(dvd_t *d)
{
    const u8_t *t = table(d->vmg, 0xc4);
    int n = t && d->sprm[TITLE] >= 1 && d->sprm[TITLE] <= be16(t) ? t[8 + 12 * (d->sprm[TITLE] - 1) + 1] : 1;
    d->sprm[ANGLE] = d->sprm[ANGLE] >= n ? 1 : d->sprm[ANGLE] + 1;  // from the next cell with angles on
}

int dvd_title(dvd_t *d, int *chapter, int *chapters)
{
    *chapter = d->sprm[CHAPTER];
    chapter_list(d, d->sprm[VTS_TITLE], chapters);
    return d->domain == DVD_TITLE ? d->sprm[TITLE] : 0;
}
