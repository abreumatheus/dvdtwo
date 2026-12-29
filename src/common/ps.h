// MPEG-2 video: counting pictures
#ifndef PS_H
#define PS_H

// Pictures whose start code is between p and end
int ps_pictures(const unsigned char *p, const unsigned char *end);

#endif
