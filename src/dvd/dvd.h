// The navigation of a DVD-Video disc: its files, menus, chapters and the little programs that connect them.
// It says which sector to play next. No PS2 calls, so it is also tested on the Mac, against libdvdnav.
// There is no decryption here: dvd_scrambled() finds encrypted sectors; the player decrypts them with css.c.
#ifndef DVD_H
#define DVD_H

typedef unsigned char u8_t;

enum { DVD_FIRST, DVD_VMGM, DVD_VTSM, DVD_TITLE };                              // domains
enum { DVD_MENU_TITLE = 2, DVD_MENU_ROOT = 3, DVD_MENU_SUB, DVD_MENU_AUDIO, DVD_MENU_ANGLE, DVD_MENU_CHAPTER };
enum { DVD_UP, DVD_DOWN, DVD_LEFT, DVD_RIGHT };

typedef enum {
    DVD_SECTOR,  // play d->lbn. If dvd_is_nav(), give it to dvd_nav() before asking again
    DVD_WAIT,    // let all that was read play until its end, wait for d->still seconds (255: for the viewer), then dvd_continue()
    DVD_STOP     // the disc has nothing more to play
} dvd_event_t;

typedef struct {
    int type, a, b, button;
} dvd_link_t;

typedef struct {  // from dvd_buttons(): of the menu on a VOBU, all from a nav sector
    int count, selected, colours[2];  // of the selected button: 4 colours and 4 contrasts, for selected and for activated
    int x0, y0, x1, y1;
} dvd_buttons_t;

typedef struct dvd {
    int (*read)(void *arg, unsigned lbn, int sectors, void *to);  // waits until it is there. 0: failed
    void *arg;

    unsigned ifo_lbn[100];   // of VIDEO_TS.IFO and VTS_nn_0.IFO
    unsigned ifo_size[100];
    unsigned vob_first[2][100], vob_end[2][100];  // of the menu VOB [0] and the title VOBs [1] of each title set, 0 for the VMG
    u8_t *vmg, *vts_ifo;
    int vts_loaded;

    int domain, vts, pgcn, pg, cell, angle_cell;
    const u8_t *pgc;
    unsigned short gprm[16], sprm[24];
    int counter;             // which GPRMs count seconds

    struct { int valid, vts, pgcn, cell; unsigned lbn; unsigned short sprm[5]; } resume;

    unsigned lbn, vobu, vobu_end, next_vobu;
    int need_nav, waiting, still, ended, jumped;  // jumped: what is still playing doesn't lead to what comes now
} dvd_t;

int dvd_open(dvd_t *d);                                 // after setting read and arg. 0: not a DVD-Video disc
void dvd_close(dvd_t *d);
dvd_event_t dvd_next(dvd_t *d);
void dvd_nav(dvd_t *d, const u8_t *sector);
void dvd_continue(dvd_t *d);
void dvd_second(dvd_t *d);                              // call it once a second

int dvd_is_nav(const u8_t *sector);
int dvd_scrambled(const u8_t *sector);
// For css_decrypt(): the part of the disc d->lbn is in, as a group of 0 to 199, its first sector and the first one after it
int dvd_part(const dvd_t *d, unsigned *first, unsigned *end);

// What the viewer does. They return whether it led somewhere else: then throw away what was read
int dvd_menu(dvd_t *d, int menu);                       // in a menu: back to the film
int dvd_chapter(dvd_t *d, int by);
int dvd_skip(dvd_t *d, const u8_t *nav, int seconds);   // by 10, 60 or their negatives, from this nav sector
int dvd_activate(dvd_t *d, const u8_t *nav);            // the selected button
int dvd_move(dvd_t *d, const u8_t *nav, int direction); // here: 2 if the button acts at once, 1 if another one is selected
void dvd_angle(dvd_t *d);
int dvd_next_audio(dvd_t *d);
int dvd_next_subtitle(dvd_t *d);

// Buttons of the nav sector that is on screen. 0: none
int dvd_buttons(dvd_t *d, const u8_t *nav, dvd_buttons_t *b, int activated);
int dvd_new_buttons(dvd_t *d, const u8_t *nav);         // when this nav sector comes on screen. 1: act on the selected button now

// Which streams to play: numbers inside the file, or -1
int dvd_audio_stream(dvd_t *d);
int dvd_subtitle_stream(dvd_t *d, int *on);             // on: 0 if only subtitles that must be seen are wanted
const u8_t *dvd_palette(dvd_t *d);                      // 16 times 0, Y, Cr, Cb
int dvd_wide(dvd_t *d);                                 // whether the picture is 16:9
int dvd_audio_count(dvd_t *d);
int dvd_subtitle_count(dvd_t *d);
const char *dvd_language(dvd_t *d, int subtitle, int n);  // two letters, or "--"
int dvd_title(dvd_t *d, int *chapter, int *chapters);

unsigned dvd_be32(const u8_t *p);
unsigned dvd_be16(const u8_t *p);
int dvd_command(dvd_t *d, const u8_t *commands, int count, dvd_link_t *link);  // for the tests

#endif
