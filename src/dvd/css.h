#ifndef CSS_H
#define CSS_H

// Reads sectors into memory and waits until they are there. 0: failed
typedef int (*css_read_t)(void *arg, unsigned lbn, int sectors, void *to);

int css_open(css_read_t read, void *arg, unsigned sectors);  // sectors: how many the disc has. 0: failed
void css_close(void);

// Descrambles one sector of 2048 bytes in place, if it is scrambled. lbn: where it is on the disc.
// group: 0 to 199, which key it needs. The key is found when first needed, and kept until css_close().
// first, end: the first lbn of the part (the run of sectors played as one) that holds lbn, and the first
// lbn after it, so first <= lbn < end. The search for the key reads only from first to end - 1, and not
// beyond the disc; it reads forwards first, and backwards too if that finds nothing near.
// 1: the sector is clear now, or already was. 0: no key could be found, and the sector is unchanged
// -1: a read failed while looking for the key; the sector is unchanged, and a later call may work
int css_decrypt(unsigned char *sector, unsigned lbn, int group, unsigned first, unsigned end);

#endif
