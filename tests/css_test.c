/* Tests for css.c, Mac only. Build and run: see the README */
#include <CommonCrypto/CommonDigest.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/dvd/css.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void hex(const char *h, unsigned char *out, int n) {
    int i; unsigned v;
    for (i = 0; i < n; i++) { sscanf(h + 2 * i, "%2x", &v); out[i] = (unsigned char)v; }
}

static void test_values(void) {
    static const char *rows[4][4] = {
        {"0000000000", "0000000000", "acab88df1d99887ae28e1f1d4eb5f7ac", "e58ed1efdabf74be57a7df7e3c88a4379f0998975a2f1af6d91b3d3fe15fe9c7"},
        {"123456789a", "0000000000", "a451641d140fe5b56f62885646a5c01d", "9a604dcbd475414d7c465286f1c89a98a8d46b9f39a4f84f099fe4b837dce83f"},
        {"123456789a", "a1b2c3d4e5", "be9da36476ecb458225b40bb515aa7a4", "a55b5d0ca5d2350aa7755de7ee975e73108af04f5c07444b83d111b838d1de18"},
        {"ffffffffff", "0102030405", "0c1a6d03b7cfaf6a518497e9e5573861", "fdf955f394ae61bb10cf33b2867d026dfd84d9b919ec92749de6adfb51f465a6"}};
    unsigned char s[2048], k[5], first[16], sha[32], got[32];
    int r, n;
    for (r = 0; r < 4; r++) {
        memset(s, 0, sizeof s);
        memcpy(s, "\0\0\1\xba", 4); memcpy(s + 14, "\0\0\1\xe0", 4); s[20] = 0xb0;
        hex(rows[r][1], s + 84, 5);
        for (n = 128; n < 2048; n++) s[n] = (unsigned char)n;
        hex(rows[r][0], k, 5); hex(rows[r][2], first, 16); hex(rows[r][3], sha, 32);
        descramble(s, k, 2048);
        CC_SHA256(s + 128, 1920, got);
        CHECK(!memcmp(s + 128, first, 16) && !memcmp(got, sha, 32));
    }
}

static void test_reference(const char *path) { /* cases from reference.py vectors */
    static char line[2 * (5 + 2048 + 2048) + 8];
    unsigned char k[5], s[2048], want[2048];
    int n = 0, bad = 0;
    FILE *f = fopen(path, "r");
    CHECK(f != NULL);
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        hex(line, k, 5); hex(line + 11, s, 2048); hex(line + 11 + 4097, want, 2048);
        descramble(s, k, 2048);
        bad += memcmp(s, want, 2048) != 0;
        n++;
    }
    fclose(f);
    printf("reference.py: %d sectors compared, %d differ\n", n, bad);
    CHECK(n >= 1000 && bad == 0);
}

static unsigned rnd_state = 12345;
static unsigned rnd(void) { /* xorshift32 */
    rnd_state ^= rnd_state << 13; rnd_state ^= rnd_state >> 17; rnd_state ^= rnd_state << 5;
    return rnd_state;
}
static void rnd_bytes(unsigned char *p, int n) { while (n--) *p++ = (unsigned char)rnd(); }

#define KNOWN 9 /* bytes known to kinds 1 and 2 */

/* The attack from byte 128 with the first n bytes of z known */
static int attack_n(const unsigned char *z, unsigned n, unsigned *l, unsigned *m) {
    unsigned char zz[W], k[W];
    memset(zz, 0, W); memset(k, 0, W);
    memcpy(zz, z, n); memset(k, 0xff, n);
    return attack(zz, k, 0, l, m);
}

static void keystream(const unsigned char *k, const unsigned char *s, unsigned char *z, int n) {
    unsigned l, m, x = 0;
    int i;
    start(k, s, &l, &m);
    for (i = 0; i < n; i++) z[i] = (unsigned char)(x = (lstep(&l) ^ 0xff) + mstep(&m) + (x >> 8));
}

static void test_attack(void) {
    unsigned char s[128], k[5], z[KNOWN], got[5];
    unsigned l, m;
    int i, ok = 0, none = 0;
    for (i = 0; i < 200; i++) {
        rnd_bytes(k, 5); rnd_bytes(s + 84, 5);
        keystream(k, s, z, KNOWN);
        ok += attack_n(z, KNOWN, &l, &m) && (to_key(l, m, s, got), !memcmp(got, k, 5));
    }
    for (i = 0; i < 200; i++) { /* wrong plaintext: random bytes, or the right ones with one byte changed */
        rnd_bytes(k, 5); rnd_bytes(s + 84, 5);
        keystream(k, s, z, KNOWN);
        if (i & 1) rnd_bytes(z, KNOWN);
        else z[rnd() % KNOWN] ^= (unsigned char)(1 + rnd() % 255);
        none += !attack_n(z, KNOWN, &l, &m);
    }
    printf("attack: %d of 200 keys found, %d of 200 wrong guesses gave no key\n", ok, none);
    CHECK(ok == 200 && none == 200);
    for (i = 0, ok = 0; i < 10000; i++) { /* the steps back undo the steps */
        l = rnd() & 0x1ffff; m = rnd() & 0x1ffffff;
        unsigned l1 = l, m1 = m;
        lstep(&l1); mstep(&m1);
        ok += lback(l1) == l && mback(m1) == m;
    }
    CHECK(ok == 10000);
    for (i = 0, ok = 0; i < 20; i++) { /* from a later byte: bytes 5..8 and 12..17 known, byte 4 low 5 bits */
        unsigned char zz[W], kk[W];
        rnd_bytes(k, 5); rnd_bytes(s + 84, 5);
        keystream(k, s, zz, W);
        memset(kk, 0, W); memset(kk + 5, 0xff, 4); memset(kk + 12, 0xff, 6); kk[4] = 0x1f;
        ok += attack(zz, kk, 5, &l, &m) && (to_key(l, m, s, got), !memcmp(got, k, 5));
        zz[13] ^= 0x10; /* one wrong byte: no key */
        ok += !attack(zz, kk, 5, &l, &m);
    }
    printf("attack from a later byte: %d of 40 right\n", ok);
    CHECK(ok == 40);
}

/* s: plain scrambled with k, by inverting [H]: s[n] = p^-1[s'[n] ^ x[n]], with the scrambling bits set */
static unsigned char inv[256];
static void scramble(unsigned char *s, const unsigned char *plain, const unsigned char *k) {
    unsigned l, m, x = 0;
    int n;
    memcpy(s, plain, 2048);
    s[20 + (s[13] & 7)] |= 0x30;
    start(k, s, &l, &m);
    for (n = 128; n < 2048; n++) {
        x = (lstep(&l) ^ 0xff) + mstep(&m) + (x >> 8);
        s[n] = inv[s[n] ^ (x & 0xff)];
    }
}

/* A made-up pack: plaintext in plain, scrambled with k into s (if k). Payload from byte 40 repeats
 * with the given period (0: random), stuff: stuffing bytes in the pack header */
static void make_sector(unsigned char *s, unsigned char *plain, const unsigned char *k, int period, int stuff) {
    int n, h = 14 + stuff;
    rnd_bytes(plain, 2048);
    memcpy(plain, "\0\0\1\xba", 4);
    plain[13] = (unsigned char)(0xf8 | stuff);
    memset(plain + 14, 0xff, (size_t)stuff);
    memcpy(plain + h, "\0\0\1\xe0\x07\xec\x80", 7);
    if (period) for (n = 40 + period; n < 2048; n++) plain[n] = plain[n - period];
    if (k) scramble(s, plain, k);
    else memcpy(s, plain, 2048);
}

static unsigned char gv[W], gk[W]; /* a guess */
static int guess_with(int (*kind)(const unsigned char *, unsigned char *, unsigned char *), const unsigned char *s) {
    memset(gv, 0, W); memset(gk, 0, W);
    return kind(s, gv, gk);
}

/* Each kind of guess on made-up sectors: right ones give the key, others none */
static void test_guess(void) {
    static const int periods[] = {1, 2, 3, 4, 5, 7, 8, 13, 16, 20, 31, 32}, steps[5] = {1, 2, -1, -3, 16};
    unsigned char s[2048], plain[2048], k[5], got[5];
    unsigned j;
    int i, n, p, c, ok = 0, none = 0, st = 0, stn = 0, g3 = 0, g3n = 0, left = 100000;
    for (i = 0; i < 12; i++) { /* kind 1: repetition */
        rnd_bytes(k, 5);
        make_sector(s, plain, k, periods[i], i % 8);
        ok += guess_with(repeats, s) && !memcmp(gv, plain + 128, KNOWN) && key_from(s, got, &left) && !memcmp(got, k, 5);
    }
    for (i = 0; i < 100; i++) { /* no pattern: turned down by every kind before the attack */
        rnd_bytes(k, 5);
        make_sector(s, plain, k, i < 50 ? 0 : 33 + i % 40, 0);
        none += !guess_with(repeats, s) && !guess_with(stairs, s) && !guess_with(gop, s) && !key_from(s, got, &left);
    }
    for (i = 0; i < 20; i++) { /* repeats up to byte 127 only: guessed wrong, no key */
        rnd_bytes(k, 5);
        make_sector(s, plain, k, 0, 0);
        for (n = 100; n < 128; n++) s[n] = (unsigned char)(i + 1);
        none += guess_with(repeats, s) && !key_from(s, got, &left);
    }
    printf("kind 1, repetition: %d of 12 periods give the key, %d of 120 bad sectors give none\n", ok, none);
    CHECK(ok == 12 && none == 120);

    for (i = 0; i < 30; i++) { /* kind 2: staircase from byte p, runs from length 1..3, several steps */
        rnd_bytes(k, 5);
        make_sector(s, plain, k, 0, i % 8);
        for (p = 60 + i, n = 1 + i % 3, c = rnd() & 255; p < 200; n++, c += steps[i % 5])
            for (j = 0; j < (unsigned)n && p < 200; j++) plain[p++] = (unsigned char)c;
        scramble(s, plain, k);
        st += guess_with(stairs, s) && !memcmp(gv, plain + 128, KNOWN) && key_from(s, got, &left) && !memcmp(got, k, 5);
        for (p = 128; p < 2048; p++) plain[p] = (unsigned char)rnd(); /* the staircase stops at 128: no key */
        scramble(s, plain, k);
        stn += guess_with(stairs, s) && !key_from(s, got, &left);
        memset(plain + 100, 7, 3); memset(plain + 103, 8, 3); memset(plain + 106, 9, 22); /* not a staircase */
        scramble(s, plain, k);
        stn += !guess_with(stairs, s);
    }
    printf("kind 2, staircase: %d of 30 give the key, %d of 60 bad sectors give none\n", st, stn);
    CHECK(st == 30 && stn == 60);

    for (p = 107; p < 125; p++) /* kind 3: GOP header at p; enough is known after 128 from p = 119 on */
        for (i = 0; i < 2; i++) {
            rnd_bytes(k, 5);
            make_sector(s, plain, k, 0, i * 3);
            memcpy(plain + p, "\0\0\1\xb8", 4);
            plain[p + 7] &= 0xe0;
            memcpy(plain + p + 8, "\0\0\1\0", 4);
            memcpy(plain + p + 16, "\0\0\1\xb5\x8f\xff", 6);
            scramble(s, plain, k);
            n = guess_with(gop, s) ? cost(gk, &j) : -1;
            if (p >= 119) g3 += n == (p == 120 ? 1 : 4) && key_from(s, got, &left) && !memcmp(got, k, 5);
            else g3 += n == 0 && !key_from(s, got, &left);
            memcpy(plain + p + 8, "\0\0\1\xb2", 4); /* user data instead of a picture: no key */
            scramble(s, plain, k);
            g3n += !key_from(s, got, &left);
        }
    printf("kind 3, GOP header: %d of 36 as expected, %d of 36 bad sectors give none\n", g3, g3n);
    CHECK(g3 == 36 && g3n == 36);
}

/* A made-up disc, made on the fly: parts with their own key, a few sectors that repeat */
static struct {
    unsigned sectors, split[2], usable[4], fail, reads, read, end, low, limit; /* low, limit: first and end given */
    unsigned back, lowest; /* sectors read below the asked one, and the lowest read */
    int bait; /* every sector's clear bytes repeat, but its plaintext doesn't carry on */
    unsigned char key[3][5];
} disc;

static void disc_sector(unsigned lbn, unsigned char *s, unsigned char *plain) {
    unsigned saved = rnd_state;
    int i, period = 0;
    for (i = 0; i < 4; i++) if (disc.usable[i] == lbn) period = 1 + lbn % 32;
    rnd_state = lbn * 2654435761u + 1;
    make_sector(s, plain, disc.key[(lbn >= disc.split[0]) + (lbn >= disc.split[1])], period, (int)(lbn % 8));
    if (disc.bait) memset(s + 100, 7, 28), memset(plain + 100, 7, 28);
    rnd_state = saved;
}

static int disc_read(void *arg, unsigned lbn, int n, void *to) {
    unsigned char plain[2048];
    int i;
    CHECK(arg == &disc && n > 0 && lbn < disc.sectors && (unsigned)n <= disc.sectors - lbn);
    CHECK(lbn + (unsigned)n <= disc.limit && lbn >= disc.low); /* only from first to end - 1 */
    disc.reads++; disc.read += (unsigned)n;
    if (lbn < disc.lowest) disc.lowest = lbn;
    if (lbn + (unsigned)n > disc.end) disc.end = lbn + (unsigned)n;
    if (disc.fail >= lbn && disc.fail < lbn + (unsigned)n) return 0;
    for (i = 0; i < n; i++) disc_sector(lbn + (unsigned)i, (unsigned char *)to + 2048 * i, plain);
    return 1;
}

/* A new disc: sectors, the first lbn of parts 1 and 2, the sectors that repeat (0: none) */
static void new_disc(unsigned sectors, unsigned split1, unsigned split2, unsigned u0, unsigned u1) {
    memset(&disc, 0, sizeof disc);
    disc.sectors = sectors; disc.split[0] = split1; disc.split[1] = split2;
    disc.usable[0] = u0 ? u0 : ~0u; disc.usable[1] = u1 ? u1 : ~0u; disc.usable[2] = disc.usable[3] = ~0u;
    disc.fail = disc.lowest = ~0u;
    rnd_bytes(disc.key[0], 15);
    CHECK(css_open(disc_read, &disc, sectors));
}

/* css_decrypt of sector lbn: 1 if it returned want and the sector came out right (or unchanged, if want is 0 or -1) */
static int decrypt(unsigned lbn, int group, unsigned first, unsigned end, int want) {
    unsigned char s[2048], plain[2048], before[2048];
    disc_sector(lbn, s, plain);
    memcpy(before, s, 2048);
    disc.low = first; disc.limit = end;
    if (css_decrypt(s, lbn, group, first, end) != want) return 0;
    return !memcmp(s, want > 0 ? plain : before, 2048);
}

static void test_disc(void) {
    unsigned char s[2048], plain[2048], first[5];
    unsigned r;
    int i;

    new_disc(1000, 1000, 1000, 0, 0); /* not scrambled: unchanged, no reads */
    make_sector(s, plain, NULL, 1, 3);
    memcpy(plain, s, 2048);
    CHECK(css_decrypt(s, 7, 0, 0, 1000) == 1 && !memcmp(s, plain, 2048) && disc.reads == 0);

    new_disc(1000, 1000, 1000, 5, 0); /* its own key, with 5 stuffing bytes in the pack header */
    CHECK(decrypt(5, 0, 0, 1000, 1) && disc.reads == 0);

    new_disc(1000, 1000, 1000, 50, 0); /* only a later sector gives the key */
    CHECK(decrypt(10, 0, 0, 1000, 1) && disc.reads > 0 && disc.end <= 50 + CHUNK && disc.lowest > 10);
    r = disc.reads;
    CHECK(decrypt(11, 0, 0, 1000, 1) && decrypt(999, 0, 0, 1000, 1) && disc.reads == r);

    new_disc(1000, 100, 1000, 20, 130); /* two groups, back and forth */
    CHECK(decrypt(10, 0, 0, 100, 1) && decrypt(110, 1, 100, 1000, 1));
    r = disc.reads;
    for (i = 0; i < 10; i++) CHECK(decrypt(11 + (unsigned)i, 0, 0, 100, 1) && decrypt(111 + (unsigned)i, 1, 100, 1000, 1));
    CHECK(disc.reads == r && memcmp(disc.key[0], disc.key[1], 5));

    new_disc(1000, 1000, 1000, 0, 0); /* no usable sector: 0, unchanged, every sector of the part read once */
    CHECK(decrypt(10, 0, 0, 1000, 0) && disc.end == 1000 && disc.lowest == 0 && disc.read == 999);
    r = disc.reads;
    CHECK(decrypt(11, 0, 0, 1000, 0) && disc.reads == r); /* not searched again */

    new_disc(100, 100, 100, 0, 0); /* end beyond the disc: never beyond the disc */
    CHECK(decrypt(95, 0, 0, 1000, 0) && disc.end == 100 && decrypt(99, 1, 0, 1000, 0) && disc.end == 100);

    new_disc(100000, 100000, 100000, 30000, 0); /* stops after 20,000 sectors */
    CHECK(decrypt(0, 0, 0, 100000, 0) && disc.read == 20000 && disc.end == 20001);
    new_disc(100000, 100000, 100000, 0, 0); /* both ways */
    CHECK(decrypt(50000, 0, 0, 100000, 0) && disc.read == 20000 && disc.lowest < 50000 && disc.end > 50001);

    new_disc(1000, 1000, 1000, 600, 100); /* forwards first: a key 400 sectors ahead is found before one 100 behind */
    CHECK(decrypt(200, 0, 0, 1000, 1) && disc.lowest > 200 && disc.read <= 400 + CHUNK);
    new_disc(1000, 1000, 1000, 900, 100); /* but 512 forwards, then backwards: a key 100 behind beats one 700 ahead */
    CHECK(decrypt(200, 0, 0, 1000, 1) && disc.end <= 200 + 1 + 512 && disc.read <= 512 + 100 + CHUNK);
    new_disc(1000, 1000, 1000, 50, 0); /* near the end of a part, the key is only behind */
    CHECK(decrypt(990, 0, 0, 1000, 1) && disc.lowest <= 50);
    new_disc(1000, 1000, 1000, 50, 0); /* never below first */
    CHECK(decrypt(990, 0, 60, 1000, 0) && disc.lowest == 60);

    new_disc(1000, 1000, 1000, 50, 0); /* a read fails: -1, unchanged */
    disc.fail = 30;
    CHECK(decrypt(10, 0, 0, 1000, -1) && disc.end <= 30 + CHUNK);
    disc.fail = ~0u; /* it may work next time */
    CHECK(decrypt(10, 0, 0, 1000, 1));
    new_disc(1000, 1000, 1000, 50, 0); /* a read fails during a backward stretch: -1 too */
    disc.fail = 500;
    CHECK(decrypt(990, 0, 0, 1000, -1) && disc.lowest <= 500 && disc.end == 1000);
    disc.fail = ~0u;
    CHECK(decrypt(990, 0, 0, 1000, 1));
    new_disc(1000, 1000, 1000, 900, 0); /* a failure after part of the window was searched: nothing remembered */
    disc.fail = 700;
    CHECK(decrypt(10, 0, 0, 1000, -1) && disc.read > 512 && d.to[0] == 0);
    disc.fail = ~0u;
    r = disc.reads;
    CHECK(decrypt(10, 0, 0, 1000, 1) && disc.reads > r); /* searched again, and found */

    new_disc(1000, 1000, 1000, 5, 0); /* a second css_open forgets the first disc */
    CHECK(decrypt(5, 0, 0, 1000, 1));
    memcpy(first, disc.key[0], 5);
    new_disc(1000, 1000, 1000, 5, 0);
    CHECK(memcmp(first, disc.key[0], 5) && decrypt(5, 0, 0, 1000, 1));

    new_disc(1000, 100, 1000, 60, 105); /* the search stays inside the part: its own key, from behind */
    CHECK(decrypt(95, 0, 0, 100, 1) && disc.end <= 100);
    CHECK(decrypt(105, 1, 100, 1000, 1));
    disc.end = 0; disc.lowest = ~0u;
    CHECK(decrypt(70, 2, 70, 80, 0) && disc.end == 80 && disc.lowest == 71); /* nothing in 70..79 */
    r = disc.reads;
    CHECK(decrypt(75, 2, 70, 80, 0) && disc.reads == r);                  /* looked at all of it before */
    CHECK(decrypt(75, 2, 50, 80, 1));                                     /* a longer part: searched again */

    new_disc(100000, 100000, 100000, 0, 0); /* every sector a bait: the search stops after ATTACKS units */
    disc.bait = 1;
    CHECK(decrypt(0, 0, 0, 100000, 0) && disc.read == ATTACKS);

    new_disc(1000, 1000, 1000, 5, 0); /* bad calls */
    disc_sector(5, s, plain);
    CHECK(css_decrypt(s, 5, -1, 0, 1000) == 0 && css_decrypt(s, 5, 200, 0, 1000) == 0);
    CHECK(css_decrypt(s, 5, 0, 0, 5) == 0 && css_decrypt(s, 5, 0, 6, 1000) == 0);
    css_close();
    css_close();
    disc_sector(5, s, plain);
    memcpy(plain, s, 2048);
    CHECK(css_decrypt(s, 5, 0, 0, 1000) == 0 && !memcmp(s, plain, 2048) && disc.reads == 0);
    CHECK(css_open(NULL, &disc, 10) == 0 && css_open(disc_read, &disc, 0) == 0);
}

/* The chance of a false key, on random data. At n known bytes an attack has 2^17 candidates, each passing
 * n - 3 check bytes and one bit: about 2^(17 - 8(n-3) - 1) false keys. Counted where that is large enough
 * to see (n = 5: about 1, n = 6: 2^-8), then none at n = KNOWN (2^-32), also through whole random sectors. */
static void test_false_keys(void) {
    unsigned char z[KNOWN], s[2048], plain[2048], k[5];
    unsigned l, m;
    int i, f5 = 0, f6 = 0, f9 = 0, fs = 0, left = 100000;
    for (i = 0; i < 256; i++) { rnd_bytes(z, 5); f5 += attack_n(z, 5, &l, &m); }
    for (i = 0; i < 2048; i++) { rnd_bytes(z, 6); f6 += attack_n(z, 6, &l, &m); }
    for (i = 0; i < 2048; i++) { rnd_bytes(z, KNOWN); f9 += attack_n(z, KNOWN, &l, &m); }
    for (i = 0; i < 2048; i++) { /* random sectors whose clear bytes repeat at the end */
        rnd_bytes(k, 5);
        make_sector(s, plain, k, 0, i % 8);
        memset(s + 128 - 9 - i % 20, (int)rnd() & 255, 9 + (size_t)(i % 20));
        fs += key_from(s, k, &left);
    }
    printf("false keys: n=5 %d of 256 (about 94 expected: one candidate, e^-1), n=6 %d of 2048 (about 8), "
           "n=%d %d of 2048, random sectors %d of 2048\n", f5, f6, KNOWN, f9, fs);
    CHECK(f5 > 60 && f5 < 130 && f6 > 0 && f6 < 25 && f9 == 0 && fs == 0 && left == 100000 - 2048);
    /* from a later byte: 2^19 candidates (l, carry, bit) and bits 8 and 21: about 2^(17 - bits) false keys */
    for (i = 0, f5 = f6 = 0; i < 128; i++) {
        unsigned char zz[W], kk[W];
        rnd_bytes(zz, W);
        memset(kk, 0, W); memset(kk + 5, 0xff, 5); kk[4] = 0x1f; /* 21 bits besides the first 3 bytes: 2^-4 */
        f5 += attack(zz, kk, 5, &l, &m);
        memset(kk + 12, 0xff, 4); /* 53 bits: 2^-36 */
        f6 += attack(zz, kk, 5, &l, &m);
    }
    printf("false keys from a later byte: 21 bits %d of 128 (about 8 expected), 53 bits %d of 128\n", f5, f6);
    CHECK(f5 > 0 && f5 < 25 && f6 == 0);
}

int main(int argc, char **argv) {
    int i;
    make_tables();
    for (i = 0; i < 256; i++) inv[pal[i]] = (unsigned char)i;
    test_values();
    test_reference(argc > 1 ? argv[1] : "vectors.txt");
    test_attack();
    test_guess();
    test_disc();
    test_false_keys();
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
