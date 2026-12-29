// What a sector of a DVD film holds. No PS2 calls.
#ifndef PACK_H
#define PACK_H

enum { PACK_NOTHING, PACK_VIDEO, PACK_SOUND, PACK_SUBTITLE };

typedef struct {
    int kind, stream;           // stream: 0x80-0x87 Dolby Digital, 0x88-0x8f DTS, 0xa0-0xa7 PCM, 0xc0-0xc7 MPEG sound; subtitles 0x20-0x3f
    const unsigned char *data;
    int size;
    int timed;                  // whether time is known: of the first picture or frame of sound that starts in here
    unsigned time;              // in 1/90000 s
    int first;                  // of sound: where that one starts, from data
    unsigned char pcm[3];       // the header of PCM: emphasis and frame number; size, rate and channels; dynamic range
    unsigned clock;             // when the disc's own clock says that this sector has to be there, in 1/90000 s
} pack_t;

void pack_open(pack_t *p, const unsigned char *sector);

#endif
