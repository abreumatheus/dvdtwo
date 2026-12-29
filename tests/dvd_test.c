// dvd.c against libdvdnav, which only this test uses: dvd_test disc.iso
#include <assert.h>
#include <dvdnav/dvdnav.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "../src/dvd/dvd.h"

// From the inside of libdvdnav, in its static library
typedef struct { uint16_t SPRM[24], GPRM[16]; uint8_t GPRM_mode[16]; struct timeval GPRM_time[16]; } registers_t;
typedef struct { int command; uint16_t data1, data2, data3; } link_t;
int32_t vmEval_CMD(void *commands, int32_t count, registers_t *r, link_t *l);

static FILE *iso;
static int read_iso(void *arg, unsigned lbn, int n, void *to)
{
    (void)arg;
    return !fseek(iso, lbn * 2048L, SEEK_SET) && fread(to, 2048, n, iso) == (size_t)n;
}

static void commands(void)
{
    long i, links = 0;
    for (i = 0; i < 1000000; i++) {
        unsigned char c[8 * 3];
        registers_t r = {0};
        dvd_t d = {0};
        link_t theirs = {0};
        dvd_link_t ours = {0};
        int k, a, b;
        for (k = 0; k < 24; k++) c[k] = rand() >> 8;
        for (k = 0; k < 3; k++) {
            unsigned char *q = c + 8 * k;
            if (q[0] >> 5 > 4) q[0] &= 0x9f;                              // 5 and 6: see below
            if (rand() & 1) q[1] &= 0x8f;                                 // more that are always true
            if (!(q[0] >> 5)) { q[1] &= 0xf3; if ((q[1] & 15) == 1) q[7] = k + 2; if ((q[1] & 15) == 3) q[1] &= 0xf0; }  // only forward; parental control differs on purpose
            if ((q[0] >> 5) >= 2 && (q[0] & 15) == 8) q[0] ^= 1;          // not random numbers
            if (q[0] >> 5 == 2 && (q[0] & 15) == 3) q[5] &= 0x7f;         // no counting
            if (q[0] >> 5 == 2 && (q[0] & 15) == 2) q[0] ^= 4;            // the timer: libdvdnav leaves it out
            if (q[0] >> 5 > 2 && (q[0] & 15) == 5) q[0] ^= 1;             // libdvdnav's products overflow
            if ((q[0] & 15) == 2 && q[0] >> 5 > 2) { q[0] &= 0xef; q[q[0] >> 5 == 3 ? 5 : 3] &= 0x0f; }  // swapping is only for two GPRMs
            if (q[0] >> 5 && ((q[7] & 31) > 16 || !(0x13eef >> (q[7] & 31) & 1))) q[7] &= 0xe3;  // links that don't exist
            for (a = 2; a < 8; a++) if (q[a] >= 0x80 && (q[a] & 31) > 23) q[a] &= 0x8f;
        }
        for (k = 0; k < 24; k++) d.sprm[k] = r.SPRM[k] = rand() % 5 ? rand() % 8 : rand();
        for (k = 0; k < 16; k++) d.gprm[k] = r.GPRM[k] = rand() % 5 ? rand() % 8 : rand();
        a = dvd_command(&d, c, 3, &ours);
        b = vmEval_CMD(c, 3, &r, &theirs);
        if (ours.type >= 32) ours.type -= 15;
        if (a && b) links++;
        if (a != b || (a && ours.type != theirs.command) || memcmp(d.gprm, r.GPRM, 32) || memcmp(d.sprm, r.SPRM, 48)) {
            printf("command %ld differs: returns %d %d, link %d %d (%d %d, %d %d)\n", i, a, b, ours.type, theirs.command, ours.a, theirs.data1, ours.b, theirs.data2);
            for (k = 0; k < 24; k++) printf("%02x%s", c[k], k % 8 == 7 ? "\n" : " ");
            for (k = 0; k < 24; k++) if (d.sprm[k] != r.SPRM[k]) printf("sprm %d: %d %d\n", k, d.sprm[k], r.SPRM[k]);
            for (k = 0; k < 16; k++) if (d.gprm[k] != r.GPRM[k]) printf("gprm %d: %d %d\n", k, d.gprm[k], r.GPRM[k]);
            exit(1);
        }
    }
    printf("ok, 1000000 programs, %ld ended with a link\n", links);
}

// Compare, set and link in one. libdvdnav says that it guesses these; here they are as dvdunauthor reads them
static void compare_and_set(void)
{
    static const struct { unsigned char c[8]; int equal, set, link; } t[] = {
        {{0xa1, 0x29, 1, 2, 3, 4, 5, 6}, 2, 1, 0}, {{0xa1, 0xa9, 1, 2, 3, 4, 5, 6}, -2, 1, 0}, {{0xb1, 0x29, 1, 2, 3, 4, 5, 6}, 3, 258, 0},
        {{0xc1, 0x29, 1, 2, 3, 4, 5, 6}, 2, 1, 1}, {{0xc1, 0xa9, 1, 2, 3, 4, 5, 6}, -2, 1, 1}, {{0xd1, 0x29, 1, 2, 3, 4, 5, 6}, 3, 258, 1}};
    int i, k, same;
    for (i = 0; i < 6; i++) for (same = 0; same < 2; same++) {  // equal: this register to g4, or to 772 if negative
        dvd_t d = {0};
        dvd_link_t l = {0};
        for (k = 0; k < 16; k++) d.gprm[k] = 5000 + k;
        if (same) d.gprm[abs(t[i].equal)] = t[i].equal < 0 ? 772 : d.gprm[4];
        k = dvd_command(&d, t[i].c, 1, &l);
        assert(k == (same || t[i].link) && (!k || (l.type == 6 && l.button == 1)));
        assert(d.gprm[9] == (!same ? 5009 : t[i].set == 258 ? 258 : 5001));
    }
    puts("ok, compare and set");
}

// The next sector that libdvdnav plays. Stills are over at once if they have a time; those without wait for a button
enum { THEIR_SECTOR, THEIR_STILL, THEIR_END };
static dvdnav_t *nav;
static int their_next(unsigned char *s)
{
    for (;;) {
        int event, len;
        assert(dvdnav_get_next_block(nav, s, &event, &len) == DVDNAV_STATUS_OK);
        switch (event) {
        case DVDNAV_BLOCK_OK:
        case DVDNAV_NAV_PACKET: return THEIR_SECTOR;
        case DVDNAV_STILL_FRAME:
            if (((dvdnav_still_event_t *)s)->length == 255) return THEIR_STILL;
            dvdnav_still_skip(nav);
            break;
        case DVDNAV_WAIT: dvdnav_wait_skip(nav); break;
        case DVDNAV_STOP: return THEIR_END;
        }
    }
}

static const char *last = "nothing";
static int last_at, failed;
#define PRESSED(what) (last = what, last_at = sectors)
static void walk(const char *path, int seed)
{
    static unsigned char ours[2048], theirs[2048], pci[2048];
    static dvd_t d;
    int n, sectors = 0, moves = 0, was = -1;
    srand(seed);
    memset(&d, 0, sizeof d);
    d.read = read_iso;
    assert(dvd_open(&d));
    assert(dvdnav_open(&nav, path) == DVDNAV_STATUS_OK);
    srand(seed);  // again: dvdnav_open() did it with the time, and then no walk could be repeated
    dvdnav_set_readahead_flag(nav, 0);
    dvdnav_set_PGC_positioning_flag(nav, 1);
    dvdnav_menu_language_select(nav, "pt");
    for (n = 0; n < 25000 && moves < 60; n++) {
        dvd_event_t e;
        int t;
        while ((e = dvd_next(&d)) == DVD_WAIT && d.still != 255) dvd_continue(&d);
        t = their_next(theirs);
        if (was != d.domain * 10000 + d.pgcn * 100 + d.cell) was = d.domain * 10000 + d.pgcn * 100 + d.cell;
        if (e == DVD_STOP || t == THEIR_END) {
            if ((e == DVD_STOP) != (t == THEIR_END)) { printf("walk %d: one of us stopped, after %d sectors: %d %d\n", seed, sectors, e, t); failed++; goto done; }
            break;
        }
        if (e == DVD_WAIT || t == THEIR_STILL) {
            if ((e == DVD_WAIT) != (t == THEIR_STILL)) { printf("walk %d: one of us stands still, after %d sectors; last: %s at %d\n", seed, sectors, last, last_at); failed++; goto done; }
        } else {
            assert(read_iso(NULL, d.lbn, 1, ours));
            if (memcmp(ours, theirs, 0x26) || memcmp(ours + 0x40e, theirs + 0x40e, 1000)) {
                printf("walk %d: another sector after %d: ours %u, domain %d vts %d pgc %d cell %d; last: %s at %d; theirs is %u of its VOB, starts %08x %08x\n", seed, sectors, d.lbn, d.domain, d.vts, d.pgcn, d.cell, last, last_at,
                       dvd_is_nav(theirs) ? dvd_be32(theirs + 0x40b) : 0, dvd_be32(theirs), dvd_be32(theirs + 14));
                failed++;
                goto done;
            }
            sectors++;
            if (dvd_is_nav(ours)) { dvd_nav(&d, ours); memcpy(pci, ours, 2048); dvd_new_buttons(&d, pci); }
        }
        // Press something now and then
        if (e == DVD_WAIT || (dvd_is_nav(ours) && rand() % 40 == 0)) {
            pci_t *p = dvdnav_get_current_nav_pci(nav);
            dvd_buttons_t b;
            int what = rand() % 10, button, there;
            if (dvd_buttons(&d, pci, &b, 0)) {
                dvdnav_get_current_highlight(nav, &button);
                if (button > b.count) dvdnav_button_select(nav, p, button = b.selected);  // it stays on a button that this menu doesn't have
                if (button != b.selected) { printf("walk %d: selected button %d, theirs %d; domain %d, last: %s at %d of %d\n", seed, b.selected, button, d.domain, last, last_at, sectors); failed++; goto done; }
                if (what < 5) {
                    int way = rand() % 4;
                    static dvdnav_status_t (*const their[])(dvdnav_t *, pci_t *) = {dvdnav_upper_button_select, dvdnav_lower_button_select, dvdnav_left_button_select, dvdnav_right_button_select};
                    dvd_move(&d, pci, way);
                    their[way](nav, p);
                } else {
                    PRESSED("button");
                    dvdnav_button_activate(nav, p);
                    dvd_activate(&d, pci);
                    moves++;
                }
                dvdnav_get_current_highlight(nav, &there);
                if (what < 5 && there != d.sprm[8] >> 10) { printf("walk %d: another button, %d %d\n", seed, d.sprm[8] >> 10, there); exit(1); }
            } else if (what < 2) {
                int part, title;
                dvdnav_current_title_info(nav, &title, &part);
                if (d.domain == DVD_TITLE) {
                    int chapter, chapters;
                    if (dvd_title(&d, &chapter, &chapters) != title || chapter != part) { printf("walk %d: title %d chapter %d, theirs %d %d\n", seed, d.sprm[4], chapter, title, part); exit(1); }
                    PRESSED("chapter");
                    if (dvd_chapter(&d, 1)) dvdnav_part_play(nav, title, part + 1);
                    moves++;
                }
            } else if (what == 2 && d.domain == DVD_TITLE) {
                PRESSED("menu");
                int a = dvdnav_menu_call(nav, DVD_MENU_Root) == DVDNAV_STATUS_OK, b = dvd_menu(&d, DVD_MENU_ROOT);
                if (a != b) { printf("walk %d: menu %d %d\n", seed, b, a); exit(1); }
                moves++;
            }
        }
    }
    printf("walk %d ok, %d sectors, %d buttons\n", seed, sectors, moves);
done:
    dvdnav_close(nav);
    dvd_close(&d);
}

int main(int argc, char **argv)
{
    int i;
    setbuf(stdout, NULL);
    assert(argc == 2 && (iso = fopen(argv[1], "rb")));
    commands();
    compare_and_set();
    for (i = 1; i <= 30; i++) walk(argv[1], i);
    return failed != 0;
}
