// Between the main processor (EE) and the sound module on the I/O processor (IOP)
#ifndef SOUND_H
#define SOUND_H

#define SOUND_SLOTS 48     // of 1536 samples, 32 ms: 1.5 seconds
#define SOUND_SAMPLES 1536
#define SOUND_BYTES 6144   // of 16-bit stereo in that time

enum { SOUND_AC3, SOUND_DTS, SOUND_PCM };  // the receiver has to be told apart what is samples and what isn't

typedef struct {
    unsigned int size, kind, pad[2];  // of data, which goes out as it is and then zeros. 0 is silence of that kind
    union {
        unsigned char data[SOUND_BYTES];  // from ac3_burst(), three from dts_burst(), or samples
        short pcm[SOUND_SAMPLES * 2];
    };
} sound_slot_t;

// The EE writes this after the slots that it counts
typedef struct {
    unsigned int written;  // slots since the start: number n goes to n % SOUND_SLOTS
    unsigned int play;     // 0: silence, and the clock stands still
    unsigned int pad[2];
} sound_control_t;

// The IOP writes this every 5 ms
typedef struct {
    int played;              // samples that have come out, counting from the first slot
    unsigned int used;       // slots that may be written again
    unsigned int gaps;       // times that the slots ran out while playing
    unsigned int slots, control;  // where they are in the memory of the IOP. 0: not started yet
    unsigned int pad[3];
} sound_status_t;

#endif
