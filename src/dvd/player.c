// Plays the DVD-Video disc in the PS2's drive, with its menus, in 1080i. CSS-encrypted discs are decrypted with css.c.
// The sound is the clock. Times are in samples of 48 kHz on that clock, and go on evenly while the disc's own times jump.
#include <iopcontrol.h>
#include <kernel.h>
#include <libpad.h>
#include <loadfile.h>
#include <malloc.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ee_regs.h>
#include <timer.h>
#include "../common/ps.h"
#include "../common/remote.h"
#include "../ee/mpeg/libmpeg.h"
#include "../ee/pad.h"
#include "../ee/sound.h"
#include "../ee/util.h"
#include "css.h"
#include "disc.h"
#include "denoise.h"
#include "dvd.h"
#include "hd.h"
#include "pack.h"
#include "spu.h"
#include "track.h"

#define SECOND 48000
#define AHEAD (SECOND * 7 / 10)  // how much of the disc is taken apart before its time: so long a change of sound takes to be heard
#define BEHIND 256               // libmpeg goes back in its input by up to 11 quadwords
#define CHUNK 32768
#ifndef SOUND_DELAY
#define SOUND_DELAY 0            // ms. For a receiver that takes this much longer than the television: shows the pictures later
#endif

static dvd_t dvd;
static enum { PLAYING, WAITING, STOPPED, ENCRYPTED, UNREADABLE } state;  // of taking the disc apart
static int need;                 // dvd.lbn is wanted
static int paused, begun;        // begun: the clock runs since the last jump

// ---- The timeline: where the disc's times are on the clock

static unsigned zero, expected;  // this time of the disc is at zero_at; the end of the last piece
static int zero_at, fresh;       // fresh: what comes next has nothing to do with what was before
static int now_reading;          // the disc's clock, on ours

#define CLOCK (*sound_played)
static int on_clock(unsigned t) { return zero_at + (int)((long long)(int)(t - zero) * 8 / 15); }

// ---- What waits for its time

#define NAVS 32
static struct { int time; u8 sector[2048]; } navs[NAVS];
static u32 nav_first, nav_end;
#define SPUS 8
static struct { spu_t spu; int time; u8 palette[64]; } spus[SPUS];
static u32 spu_first, spu_end;
static struct { short slot, size; const u8 *data; int timed, time, wide; } video[DISC_SLOTS];
static u32 video_first, video_end;
static track_t track;
static int sound_stream = -1, subtitle_stream = -1, subtitle_on;

static void choose_streams(void)
{
    static const u8 first[] = {0x80, 0, 0xc0, 0xc0, 0xa0, 0, 0x88, 0};
    int n = dvd_audio_stream(&dvd), stream = n < 0 ? -1 : first[n >> 8 & 7] + (n & 7);
    if (stream != sound_stream) track_start(&track, sound_stream = stream);
    n = dvd_subtitle_stream(&dvd, &subtitle_on);
    n = n < 0 ? -1 : n + 0x20;
    if (n != subtitle_stream) {
        subtitle_stream = n;
        spus[spu_end % SPUS].spu.have = 0;
    }
}

// Takes the next sector apart. 0: nothing to do now
static int take(void)
{
    u8 *s;
    pack_t p;
    int n;
    if (state != PLAYING) return 0;
    if (!fresh && now_reading - CLOCK > AHEAD) return 0;  // after a jump the clock stands still until something was read
    if (video_end - video_first > DISC_SLOTS - 64 || nav_end - nav_first >= NAVS || spu_end - spu_first >= SPUS - 1 || sound_room() < 8) return 0;
    if (!need) {
        dvd_event_t e = dvd_next(&dvd);
        if (e == DVD_WAIT) { state = WAITING; return 1; }
        if (e == DVD_STOP) { state = STOPPED; return 1; }
        need = 1;
    }
    if ((n = disc_get(dvd.lbn)) < 0) return 0;
    need = 0;
    s = disc_sector(n);
    if (dvd_scrambled(s)) {
        unsigned first, end;
        int group = dvd_part(&dvd, &first, &end), done = css_decrypt(s, dvd.lbn, group, first, end);
        if (done < 0) { state = UNREADABLE; return 1; }  // disc_read() has already tried again
        if (!done || dvd_scrambled(s)) { state = ENCRYPTED; return 1; }
#ifdef LOG
        if (dvd.lbn >= 3689120 && dvd.lbn < 3689130)
            note("DEC lbn %u: %02x %02x %02x %02x %02x %02x %02x %02x | %02x %02x %02x %02x %02x %02x %02x %02x",
                 dvd.lbn, s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7],
                 s[28], s[29], s[30], s[31], s[32], s[33], s[34], s[35]);
#endif
    }
    if (dvd_is_nav(s)) {
        unsigned start = dvd_be32(s + 0x2d + 0x0c), end = dvd_be32(s + 0x2d + 0x10);
        if (fresh) {
            zero = start;
            zero_at = sound_end();
        } else if (start != expected) {
            zero_at = on_clock(expected);
            zero = start;
        }
        fresh = 0;
        expected = end;
        pack_open(&p, s);
        now_reading = on_clock(p.clock);  // not start: that can be 0.3 s later, and supply() would take the sound before it for missing
        dvd_nav(&dvd, s);
        choose_streams();
        navs[nav_end % NAVS].time = on_clock(start);
        memcpy(navs[nav_end % NAVS].sector, s, 2048);
        nav_end++;
    } else if (dvd.need_nav) state = UNREADABLE;
    else if (!fresh) {
        pack_open(&p, s);
        now_reading = on_clock(p.clock);
        if (p.kind == PACK_VIDEO) {
            video[video_end % DISC_SLOTS] = (typeof(video[0])){n, p.size, p.data, p.timed, on_clock(p.time), dvd_wide(&dvd)};
            video_end++;
            return 1;  // the slot is given back when the decoder has it
        }
        if (p.kind == PACK_SOUND && p.stream == sound_stream && track_kind(p.stream) >= 0) {
            int time = on_clock(p.time), off;
            if (p.timed && !track.known && !track.have && !begun) {  // the first sound after a jump starts a slot, and the rest moves with it
                off = (time - sound_end()) % SOUND_SAMPLES;
                if (off > SOUND_SAMPLES / 2) off -= SOUND_SAMPLES;
                if (off < -SOUND_SAMPLES / 2) off += SOUND_SAMPLES;
                zero_at -= off;
                time -= off;
            }
            track_add(&track, &p, time);
        } else if (p.kind == PACK_SUBTITLE && p.stream == subtitle_stream) {
            typeof(&spus[0]) u = &spus[spu_end % SPUS];
            if (!u->spu.have) {
                if (p.timed) u->time = on_clock(p.time);
                memcpy(u->palette, dvd_palette(&dvd), 64);
            }
            if (u->spu.have || p.timed) if (spu_add(&u->spu, p.data, p.size)) spus[++spu_end % SPUS].spu.have = 0;
        }
    }
    disc_free(n);
    return 1;
}

// Keeps the sound supplied, with silence where the film has none, as it is the clock
static void supply(void)
{
    while (sound_room() > 2) {
        sound_slot_t *slot = sound_slot();
        int start = sound_end();
        if (state != PLAYING) {
            if (!track_pending(&track) && start - CLOCK >= 8 * SOUND_SAMPLES) return;
            track_slot(&track, start, slot, 1);
        } else if (fresh) return;
        else if (!track_slot(&track, start, slot, 0)) {
            if (now_reading < start + SOUND_SAMPLES) return;
            track_slot(&track, start, slot, 1);
        }
        sound_send();
    }
}

static void pump(void)
{
    int most = 64;
    disc_poll();
    while (most-- && take());
    supply();
    ms();
    while (nav_end - nav_first > 1 && navs[(nav_first + 1) % NAVS].time <= CLOCK) {
        nav_first++;
        dvd_new_buttons(&dvd, navs[nav_first % NAVS].sector);
    }
    while (spu_end - spu_first > 1 && spus[(spu_first + 1) % SPUS].time <= CLOCK) spu_first++;
}

static const u8 *nav_at(int time)
{
    u32 n, found = nav_first;
    if (nav_first == nav_end) return NULL;
    for (n = nav_first; n != nav_end && navs[n % NAVS].time <= time; n++) found = n;
    return navs[found % NAVS].sector;
}

static void begin(void)
{
    if (begun) return;
#ifdef LOG
    note("BEGIN CLOCK %d nav %u/%u", CLOCK, nav_first, nav_end);
#endif
    begun = 1;
    if (nav_first != nav_end) dvd_new_buttons(&dvd, navs[nav_first % NAVS].sector);
    sound_play(!paused);
}

// ---- Pictures

static struct { int timed, time, wide; } stamps[256];  // by number of the picture in the stream
static u32 coded;                 // pictures that went to the decoder
static u32 waited;                // for the disc, in ticks
static int ended, flushing;       // ended: the decoder has got all there is, and has given its last picture
static int width, height, frame_ms;
static u32 *small;                // for pictures that aren't 720 wide
static int last_time, last_length, last_wide, last_lines;

static int cut(u8 *from, u8 *end)  // where a picture starts, or what comes before one
{
    u8 *p;
    for (p = from; p + 4 <= end; p++) if (!p[0] && !p[1] && p[2] == 1 && (!p[3] || p[3] == 0xb3 || p[3] == 0xb8)) return p - from;
    return -1;
}

static u8 buffer[BEHIND + CHUNK + 256] __attribute__((aligned(64)));  // the decoder's input
static int sent, rest;  // of it, kept across calls
static int parted;      // the last picture ended its sequence: a still, unless more video comes

// Nothing for the decoder to do, though the disc goes on: a still picture, with sound or silence
static int still_picture(void) { return parted && !flushing && state == PLAYING && video_first == video_end; }

static int sequence_over(const u8 *data, int n)  // whether a sequence end code is the last thing in there
{
    while (n > 4 && !data[n - 1]) n--;
    return n >= 4 && !data[n - 4] && !data[n - 3] && data[n - 2] == 1 && data[n - 1] == 0xb7;
}
static int feed(void *arg);
static void *on_sequence(void *arg, MPEGSequenceInfo *info);

static void restart_decoder(void)
{
#ifdef LOG
    note("RESTART decoder");
#endif
    sent = rest = parted = 0;
    coded = 0;  // libmpeg counts from the start again, and stamps[] goes by its count
    memset(stamps, 0, sizeof stamps);
    memset(buffer, 0, BEHIND);  // or half a start code from the old place would count as a picture of the new one
    MPEG_Destroy();
    MPEG_Initialize(feed, NULL, on_sequence, NULL, NULL);
}

// libmpeg calls this when it has read all of its input
static int feed(void *arg)
{
    u8 *data = buffer + BEHIND;
    u32 since = ms();
    int over = 0;
    (void)arg;
    while (*R_EE_D4_CHCR & 0x100);
#ifdef LOG
    note("FEED enter state %d flushing %d vid %u/%u rest %d sent %d fresh %d", state, flushing, video_first, video_end, rest, sent, fresh);
#endif
    memmove(buffer, buffer + sent, BEHIND + rest);
    while (!over) {
        if (video_first != video_end) {
            typeof(&video[0]) v = &video[video_first % DISC_SLOTS];
            int crossing, count, at;
            if (rest + v->size > CHUNK) break;
            memcpy(data + rest, v->data, v->size);
            count = v->size;
            if (flushing && (at = cut(data + rest - 3, data + rest + count)) >= 0) { count = at - 3; over = 1; }
            if (count > 0) {
                crossing = ps_pictures(data + rest - 3, data + rest + (count < 3 ? count : 3));
                if (v->timed) stamps[(coded + crossing) & 255] = (typeof(stamps[0])){1, v->time, v->wide};
                coded += ps_pictures(data + rest - 3, data + rest + count);
            }
            rest += count;
            disc_free(v->slot);
            video_first++;
        } else if (flushing || state != PLAYING) over = 1;
        else if (sequence_over(data, rest)) {  // the decoder can show its last picture now; it wants some bytes after the code
            memset(data + rest, 0, 160);
            rest += 160;
            break;
        } else if (rest >= 4096) break;
        else {
            u32 t = cpu_ticks();
            pump();
            waited += cpu_ticks() - t;
            if (video_first == video_end && ms() - since > 1000) {  // it may be waiting for the clock
                begin();
                if (paused && sound_room() < 8) { paused = 0; sound_play(1); }
            }
        }
    }
    if (over) {
#ifdef LOG
        note("FEED over state %d flushing %d vid %u/%u rest %d flushnow %d", state, flushing, video_first, video_end, rest, flushing);
#endif
        static const u8 end[4] = {0, 0, 1, 0xb7};
        memcpy(data + rest, end, 4);
        memset(data + rest + 4, 0, 156);
        rest += 160;
    }
    sent = rest & ~15;
    rest -= sent;
    SyncDCache(buffer, data + sent);
    *R_EE_D4_MADR = (u32)data & 0x1fffffff;
    *R_EE_D4_QWC = sent >> 4;
    *R_EE_D4_CHCR = 0x101;
    return 1;
}

static u32 *target(void) { return width == HD_W && height > 288 ? hd_next() : small; }

static void *on_sequence(void *arg, MPEGSequenceInfo *info)
{
    (void)arg;
    width = info->m_Width;
    height = info->m_Height;
    frame_ms = info->m_MSPerFrame;
    note("video %dx%d, %d ms", width, height, frame_ms);
    return target();
}

// 704 pixels go in the middle, and fewer pixels or lines are doubled. By groups of 8 pixels, as this has to be quick
static void widen(u32 *to)
{
    const int across = width <= 352 ? 2 : 1, down = height <= 288 ? 2 : 1, left = (HD_W - width * across) / 16;
    int x, y;
    for (y = 0; y < height && y * down < HD_LINES; y++) {
        const int Y = y * down;
        const u128 *from = (const u128 *)(small + y / 16 * (width / 16) * 256 + y % 16 * 16);
        u128 *out = (u128 *)(to + HD_BLOCK(0, Y) + Y % 16 * 16);
        for (x = 0; x < HD_W / 8; x++, out += x & 1 ? 2 : 62) {
            int part = x - left;
            if (part < 0 || part >= width * across / 8) {
                out[0] = out[1] = 0;
                if (down == 2) out[4] = out[5] = 0;
            } else if (across == 1) {
                const u128 *p = from + part / 2 * 64 + (part & 1) * 2;
                __asm__ volatile("lq $8, 0(%0)\n lq $9, 16(%0)\n sq $8, 0(%1)\n sq $9, 16(%1)"
                                 :: "r"(p), "r"(out) : "$8", "$9", "memory");
                if (down == 2) { out[4] = p[0]; out[5] = p[1]; }
            } else {
                // Interleave each half with itself: ABCD becomes AABB CCDD.
                // Load and store quadwords here: gcc passes u128 as two GPRs.
                const u128 *p = from + part / 4 * 64 + part % 4;
                __asm__ volatile(
                    ".set push\n .set noreorder\n"
                    "lq $8, 0(%0)\n pextlw $9, $8, $8\n pextuw $10, $8, $8\n"
                    "sq $9, 0(%1)\n beqz %2, 1f\n sq $10, 16(%1)\n"
                    "sq $9, 64(%1)\n sq $10, 80(%1)\n"
                    "1:\n .set pop"
                    :: "r"(p), "r"(out), "r"(down == 2) : "$8", "$9", "$10", "memory");
            }
        }
    }
    SyncDCache(to, to + HD_W * HD_LINES);
    SyncDCache(small, small + HD_W * HD_LINES);
}

// ---- What goes over the pictures: subtitles, the lit button, and our own words

typedef struct {
    int spu, x0, y0, x1, y1, lit;    // which one; what shows of it
    unsigned colours, contrasts;
    spu_button_t button;
    int words, numbers;
} view_t;

static view_t drawn;                 // on the last picture
static u32 *under;                   // original pixels at the same offsets as the picture
static struct { int at, pixels; } saved[HD_LINES / 16 + 2];  // subtitle rows and two lines of text
static int saved_count;
static char words[64], numbers[192];
static u32 words_until;
static int words_count, numbers_on, numbers_count;

static void tell(const char *s)
{
    snprintf(words, sizeof words, " %s ", s);
    words_until = ms() + 2500;
    words_count++;
    note("%s", s);
}

static spu_look_t look;
static void compose(view_t *v, int time)
{
    dvd_buttons_t b;
    int have;
    u32 n;
    memset(v, 0, sizeof *v);
    have = dvd_buttons(&dvd, nav_at(time), &b, 0);
    for (n = spu_first; n != spu_end && spus[n % SPUS].time <= time; n++) v->spu = n + 1;
    if (v->spu) {
        typeof(&spus[0]) u = &spus[(v->spu - 1) % SPUS];
        spu_look(&u->spu, (time - u->time) * 15 / 8, &look);
        if (!look.on || !(subtitle_on || look.forced || have)) v->spu = 0;
    }
    if (v->spu) {
        v->x0 = look.x0; v->y0 = look.y0; v->x1 = look.x1; v->y1 = look.y1;
        memcpy(&v->colours, look.colour, 4);
        memcpy(&v->contrasts, look.contrast, 4);
        if (have && b.colours[0] | b.colours[1]) {
            v->lit = 1;
            v->button = (spu_button_t){b.x0, b.y0, b.x1, b.y1, b.colours[0] << 16 | b.colours[1]};
        }
    }
    if ((int)(words_until - ms()) > 0) v->words = words_count;
    if (numbers_on) v->numbers = numbers_count;
}

// Save just the blocks touched by an overlay. In particular a message at
// the top and subtitles at the bottom don't require copying the entire frame.
static void save_row(int y, int x0, int x1)
{
    if (x1 >= HD_W) x1 = HD_W - 1;
    if (x0 > x1) return;
    int at = HD_BLOCK(x0, y), pixels = HD_BLOCK(x1, y) + 256 - at;
    if (saved_count && saved[saved_count - 1].at + saved[saved_count - 1].pixels == at)
        saved[saved_count - 1].pixels += pixels;
    else saved[saved_count++] = (typeof(saved[0])){at, pixels};
}

static void draw(u32 *picture, const view_t *v, int lines, int again)
{
    int i;
    if (again) for (i = 0; i < saved_count; i++) {
        int at = saved[i].at, n = saved[i].pixels;
        memcpy(picture + at, under + at, n * 4);
        SyncDCache(picture + at, picture + at + n);
    }
    saved_count = 0;
    if (v->spu)
        for (i = v->y0 & ~15; i <= v->y1 && i < lines; i += 16) save_row(i, v->x0, v->x1);
    if (v->words) save_row(32, 48, 48 + (int)strlen(words) * 16 - 1);
    if (v->numbers) save_row(lines - 48, 24, 24 + (int)strlen(numbers) * 8 - 1);
    drawn = *v;
    if (!saved_count) return;
    for (i = 0; i < saved_count; i++)
        memcpy(under + saved[i].at, picture + saved[i].at, saved[i].pixels * 4);
    if (v->spu) {
        typeof(&spus[0]) u = &spus[(v->spu - 1) % SPUS];
        spu_draw(&u->spu, &look, u->palette, v->lit ? &v->button : NULL, (unsigned *)picture, lines);
    }
    if (v->words) hd_text(picture, 48, 32, 2, words);
    if (v->numbers) hd_text(picture, 24, (lines / 16 - 3) * 16, 1, numbers);
    for (i = 0; i < saved_count; i++)
        SyncDCache(picture + saved[i].at, picture + saved[i].at + saved[i].pixels);
}

// ----

static int show_as;  // how pictures with two moments in them are told apart: 0 as the disc says, 1 never, 2 always
static u32 pictures, worst, decoding;

static int video_fields(int flags)
{
    return show_as ? show_as == 2 : !(flags & MPEG_PROGRESSIVE);
}

static void *filter_picture(const void *frame, int cols, int rows, int flags)
{
    if (flushing || cols > HD_W / 16 || rows > HD_LINES / 16) return (void *)frame;
    // Reuse the buffer that isn't receiving RGB. For small pictures, widen()
    // overwrites the temporary YCbCr data after the IPU has finished with it.
    u32 *copy = target() == small ? hd_next() : small;
    denoise(copy, frame, cols, rows, video_fields(flags));
    return copy;
}

static void picture(void)  // the next one
{
    s64 number;
    u32 *to, t = cpu_ticks();
    int ok, flags;
    hd_picture_t p;
    view_t v;
    if (width) to = target();
    else to = hd_next();
    MPEG_Ended = waited = 0;
    ok = MPEG_Picture(to, &number);
#ifdef LOG
    if (MPEG_Ended) note("PICTURE ended ok %d width %d CLOCK %d", ok, width, CLOCK);
#endif
    parted = MPEG_Ended;
    if (MPEG_Ended && (state != PLAYING || flushing)) ended = 1;
    if (!ok || flushing) return;
    if (width != HD_W || height <= 288) widen(hd_next());
    to = hd_next();
    t = (cpu_ticks() - t - waited) / 29491;  // 0.1 ms
    if (pictures++ && t > worst) worst = t;
    decoding += t;
    flags = MPEG_Flags[number & 255];
    p.lines = height <= 240 || (height > 288 && height <= 480) ? 480 : 576;
    p.interlaced = video_fields(flags);
    p.bottom_first = (flags & MPEG_BOTTOM_FIRST) != 0;
    p.length = frame_ms == 42 ? 25 : frame_ms == 40 ? 24 : flags & MPEG_REPEAT ? 30 : 20;
    if (stamps[number & 255].timed) {
        last_time = stamps[number & 255].time;
        last_wide = stamps[number & 255].wide;
        stamps[number & 255].timed = 0;
    } else last_time += last_length;
    last_length = p.length * HD_FIELD / 10;
    last_lines = p.lines;
    p.wide = last_wide;
    p.time = last_time + SOUND_DELAY * 48;
    compose(&v, last_time);
    draw(to, &v, p.lines, 0);
    hd_queue(&p);
}

static void jump(void)  // somewhere else: forgets what was read
{
    u32 since = ms();
    int was = sound_play(0);
    hd_flush();
    flushing = 1;
    while (!ended) picture();
    flushing = 0;
    video_first = video_end = 0;
    nav_first = nav_end = 0;
    spu_first = spu_end = 0;
    spus[0].spu.have = 0;
    track_start(&track, sound_stream);
    disc_drop();
    restart_decoder();
    if (was) while (ms() - since < 50) disc_poll();
    sound_drop();
    need = begun = ended = paused = 0;
    fresh = 1;
    state = PLAYING;
}

static void go_on(void)  // after a wait, or a command at the end of a piece
{
#ifdef LOG
    note("GO_ON lbn %u ended %d CLOCK %d last_time %d last_length %d", dvd.lbn, ended, CLOCK, last_time, last_length);
#endif
    dvd_continue(&dvd);
    sound_play(0);
    restart_decoder();
    nav_first = nav_end = 0;
    begun = ended = 0;
    fresh = 1;
    state = PLAYING;
}

static void card(const char *a, const char *b)  // a picture with words only
{
    hd_picture_t p = {0, 20, 480, 0, 0, 0};
    u32 *to = hd_next();
    int i;
    for (i = 0; i < HD_W * HD_LINES; i++) to[i] = 0x80000000;
    hd_text(to, 56, 200, 2, a);
    hd_text(to, 56, 240, 2, b);
    SyncDCache(to, to + HD_W * HD_LINES);
    hd_unhurried(1);
    hd_queue(&p);
    while (hd_waiting());
    hd_unhurried(0);
    note("%s %s", a, b);
}

static void give_up(const char *a, const char *b)
{
    sound_play(0);
    hd_flush();
    card(a, b);
    for (;;) if (pad_new(NULL) & PAD_START) LoadExecPS2("rom0:OSDSYS", 0, NULL);
}

static void name_sound(void)
{
    static const char *const kinds[] = {"Dolby Digital", "?", "MPEG: no sound", "MPEG: no sound", "PCM", "?", "DTS", "?"};
    int n = dvd.sprm[1] & 15, stream = dvd_audio_stream(&dvd);
    char s[48];
    if (stream < 0) { tell("No sound"); return; }
    snprintf(s, sizeof s, "Sound %d of %d: %s, %s", n + 1, dvd_audio_count(&dvd), dvd_language(&dvd, 0, n), kinds[stream >> 8 & 7]);
    tell(s);
}

static int method;
static void set_method(int next)
{
    static const char *const names[] = {"Lanczos", "Sharp", "Smooth", "Detail"};
    char s[48];
    hd_method(method = next);
    snprintf(s, sizeof s, "Upscaling: %s", names[method]);
    tell(s);
}

static void next_angle(void)
{
    char s[48];
    dvd_angle(&dvd);
    snprintf(s, sizeof s, "Angle %d", dvd.sprm[3]);
    tell(s);
}

static void pause(int on)
{
    if (on == paused) return;
    paused = on;
    sound_play(!paused);
    tell(paused ? "Pause" : "Play");
}

static void controls(void)
{
    static const char *const shows[] = {"as the disc says", "film", "video"};
    static int swap, x, y, setting;  // setting: SELECT was pressed on the remote, for the next button
    static u32 setting_until;
    const u8 *nav = nav_at(CLOCK);
    dvd_buttons_t b;
    char s[48];
    int held, pressed = pad_new(&held), led = 0, menu;
    if (!pressed) return;
    if (pressed & REMOTE_SELECT) {
        setting = 1;
        tell("Settings: press a button");
        setting_until = words_until = ms() + 5000;
        return;
    }
    if (setting && pressed & 0xffff & ~PAD_SELECT) {
        setting = (int)(setting_until - ms()) > 0;
        if (setting) held |= PAD_SELECT;
        setting = setting && pressed & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN);  // moving the picture takes many presses
        setting_until = ms() + 5000;
    }
    if (held & PAD_SELECT && pressed & 0xffff) {  // settings
        if (pressed & PAD_SQUARE) {
            static const int next[SCALE_METHODS] = {
                [SCALE_LANCZOS] = SCALE_DETAIL, [SCALE_DETAIL] = SCALE_SHARP,
                [SCALE_SHARP] = SCALE_SMOOTH, [SCALE_SMOOTH] = SCALE_LANCZOS
            };
            set_method(next[method]);
        }
        if (pressed & PAD_CIRCLE) { show_as = (show_as + 1) % 3; snprintf(s, sizeof s, "Interlacing: %s", shows[show_as]); tell(s); }
        if (pressed & PAD_L1) { hd_swap(swap = !swap); tell(swap ? "Fields swapped" : "Fields normal"); }
        if (pressed & PAD_R1) numbers_on = !numbers_on;
        if (pressed & PAD_L2) {
            MPEG_Filter = MPEG_Filter ? NULL : filter_picture;
            tell(MPEG_Filter ? "Noise reduction: on" : "Noise reduction: off");
        }
        if (pressed & PAD_R2) {
            track_stereo(&track, !track.stereo);
            tell(track.stereo ? "Dolby Digital: stereo" : "Dolby Digital: optical passthrough");
        }
        if (pressed & PAD_TRIANGLE) led = dvd_menu(&dvd, DVD_MENU_TITLE);
        if (pressed & PAD_CROSS) next_angle();
        if (pressed & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN)) {
            x += pressed & PAD_RIGHT ? 2 : pressed & PAD_LEFT ? -2 : 0;
            y += pressed & PAD_DOWN ? 1 : pressed & PAD_UP ? -1 : 0;
            hd_move(x, y);
            snprintf(s, sizeof s, "Picture at %d, %d", x, y);
            tell(s);
        }
        if (led) jump();
        return;
    }
    menu = begun && dvd_buttons(&dvd, nav, &b, 0);
    if (menu) {
        int way = pressed & PAD_UP ? DVD_UP : pressed & PAD_DOWN ? DVD_DOWN : pressed & PAD_LEFT ? DVD_LEFT : pressed & PAD_RIGHT ? DVD_RIGHT : -1;
        if ((way >= 0 && dvd_move(&dvd, nav, way) == 2) || pressed & (PAD_CROSS | PAD_START | REMOTE_ENTER)) led = dvd_activate(&dvd, nav);
    } else {
        if (pressed & (PAD_CROSS | PAD_START | REMOTE_PAUSE) && (begun || paused)) pause(!paused);
        if (pressed & REMOTE_STOP && begun) pause(1);  // there is nothing to stop to
        if (pressed & (PAD_LEFT | PAD_L2 | REMOTE_BACK)) led = dvd_skip(&dvd, nav, -10);
        else if (pressed & (PAD_RIGHT | PAD_R2 | REMOTE_AHEAD)) led = dvd_skip(&dvd, nav, 10);
        else if (pressed & PAD_DOWN) led = dvd_skip(&dvd, nav, -60);
        else if (pressed & PAD_UP) led = dvd_skip(&dvd, nav, 60);
    }
    if (pressed & REMOTE_PLAY) pause(0);
    if (pressed & (PAD_TRIANGLE | REMOTE_MENU)) led = dvd_menu(&dvd, DVD_MENU_ROOT) || dvd_menu(&dvd, DVD_MENU_TITLE);
    if (pressed & REMOTE_TITLE || (pressed & REMOTE_RETURN && dvd.domain != DVD_TITLE)) led = dvd_menu(&dvd, DVD_MENU_TITLE);
    if (pressed & REMOTE_ANGLE) next_angle();
    if (pressed & REMOTE_DISPLAY) numbers_on = !numbers_on;
    if (pressed & (PAD_L1 | PAD_R1 | REMOTE_PREVIOUS | REMOTE_NEXT)) {
        int chapter, chapters;
        led = dvd_chapter(&dvd, pressed & (PAD_R1 | REMOTE_NEXT) ? 1 : -1);
        if (led && dvd_title(&dvd, &chapter, &chapters)) { snprintf(s, sizeof s, "Chapter %d of %d", chapter, chapters); tell(s); }
    }
    if (pressed & (PAD_SQUARE | REMOTE_AUDIO) && dvd_next_audio(&dvd) >= 0) { choose_streams(); name_sound(); }
    if (pressed & (PAD_CIRCLE | REMOTE_SUBTITLE) && !menu) {
        int n = dvd_next_subtitle(&dvd);
        choose_streams();
        if (n < 0) tell("No subtitles");
        else { snprintf(s, sizeof s, "Subtitles %d of %d: %s", n + 1, dvd_subtitle_count(&dvd), dvd_language(&dvd, 1, n)); tell(s); }
    }
    if (led) jump();
}

static void count(void)  // once a second
{
    static u32 before;
    static int torn, bad;
    hd_stats_t h;
    u32 n = pictures - before;
    hd_stats(&h);
    if (h.low > h.high) h.low = h.high = 0;
    snprintf(numbers, sizeof numbers, "%u ms %u.%u max %u.%u gs %d.%d late %d torn %d disc %d%% err %d sync %d %d gap %u", (unsigned)pictures,
             (unsigned)(n ? decoding / n / 10 : 0), (unsigned)(n ? decoding / n % 10 : 0), (unsigned)worst / 10, (unsigned)worst % 10,
             h.busy / 1000, h.busy / 100 % 10, h.late, h.torn, disc_low * 100 / DISC_SLOTS, disc_errors, h.low / 48, h.high / 48, (unsigned)sound_gaps());
    numbers_count++;
    // If the graphics chip can't keep up, the next method asks less of it
    bad = h.torn - torn > 5 ? bad + 1 : 0;
    torn = h.torn;
    if (bad == 2 && method != SCALE_SMOOTH) { set_method(method == SCALE_DETAIL ? SCALE_LANCZOS : method + 1); bad = 0; }
    before = pictures;
    decoding = 0;
    disc_low = DISC_SLOTS;
#ifdef LOG
    int chapter, chapters, title = dvd_title(&dvd, &chapter, &chapters);
    note("%s | %d title %d chapter %d state %d", numbers, CLOCK, title, chapter, state);
    note("DBG begun %d ended %d fresh %d wait %d need %d vid %u/%u nav %u/%u spu %u/%u now %d disc %d/%d domain %d vts %d pgcn %d cell %d lbn %u cssctx %d", begun, ended, fresh, dvd.waiting, need, video_first, video_end, nav_first, nav_end, spu_first, spu_end, now_reading, disc_low, disc_errors, dvd.domain, dvd.vts, dvd.pgcn, dvd.cell, dvd.lbn, 0);
#endif
}

static const char *prepare(void)
{
    const char *error;
    sceSifInitRpc(0);
    while (!SifIopReset("", 0));
    while (!SifIopSync());
    sceSifInitRpc(0);
    SifLoadFileInit();
    if (sbv_patch_enable_lmb()) return "Can't load modules";
    FlushCache(0);
    if ((error = sound_start())) return error;
    return pad_start();
}

int main(void)
{
    const char *error;
    s64 none;
    u32 second = 0, since = 0;
    int still = 0;
    if (!hd_init() || !(under = malloc(HD_W * HD_LINES * 4)) || !(small = memalign(64, HD_W * HD_LINES * 4))) SleepThread();
    card("dvdtwo", "Starting...");
    if ((error = prepare())) give_up(error, "");
    card("dvdtwo", "Waiting for a disc...");
    if (!disc_start()) give_up("This is not a DVD film.", "Start: PS2 menu");
    dvd.read = disc_read;
    if (!dvd_open(&dvd)) give_up("This is not a DVD film.", "Start: PS2 menu");
    if (!css_open(disc_read, NULL, disc_size())) give_up("Can't start decrypting.", "Start: PS2 menu");
    MPEG_Initialize(feed, NULL, on_sequence, NULL, &none);
    hd_clock(sound_played);
    fresh = 1;
    for (;;) {
        pump();
        controls();
        if (state == ENCRYPTED) give_up("Can't decrypt this disc.", "Start: PS2 menu");
        if (state == UNREADABLE) give_up("The disc can't be read here.", "Start: PS2 menu");
        if (!ended && !still_picture() && hd_free()) {
            still = 0;
            picture();
        }
        if (!begun && (ended || hd_waiting() >= 1)) begin();
        if (ended && !hd_waiting() && CLOCK >= last_time + last_length && !track_pending(&track)) {  // all of it has been shown
            if (state == STOPPED) give_up("The end.", "Start: PS2 menu");
            if (!still) { still = 1; since = ms(); }
            if (state == WAITING && dvd.still != 255 && ms() - since >= (u32)dvd.still * 1000) go_on();
        }
        if ((ended || paused || still_picture()) && !hd_waiting() && last_lines) {  // the picture stays, but not what is over it
            view_t v;
            compose(&v, paused ? last_time : CLOCK);
            if (memcmp(&v, &drawn, sizeof v)) {
                draw(hd_shown(), &v, last_lines, 1);
                hd_again();
            }
        }
        if (ms() - second >= 1000) {
            second = ms();
            if (!paused) dvd_second(&dvd);
            count();
            if (dvd.jumped) { dvd.jumped = 0; jump(); }
        }
    }
}
