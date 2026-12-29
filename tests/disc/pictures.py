"""Pictures and flags for the test disc: python3 pictures.py buttons|film ..."""
import struct, sys, zlib

FONT = {"P": "1E 11 1E 10 10", "L": "10 10 10 10 1F", "A": "0E 11 1F 11 11", "Y": "11 0A 04 04 04", "C": "0F 10 10 10 0F", "H": "11 11 1F 11 11",
        "T": "1F 04 04 04 04", "E": "1F 10 1E 10 1F", "R": "1E 11 1E 14 13", "S": "0F 10 0E 01 1E", "D": "1E 11 11 11 1E", "O": "0E 11 11 11 0E",
        "N": "11 19 15 13 11", "B": "1E 11 1E 11 1E", "K": "11 12 1C 12 11", "I": "0E 04 04 04 0E", "U": "11 11 11 11 0E", "1": "04 0C 04 04 0E",
        "2": "1E 01 0E 10 1F", "3": "1E 01 0E 01 1E", " ": "00 00 00 00 00"}


def png(path, w, h, dot):
    raw = b"".join(b"\0" + b"".join(bytes(dot(x, y)) for x in range(w)) for y in range(h))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def text(words, x0, y0, size):
    dots = set()
    for i, letter in enumerate(words):
        for row, bits in enumerate(FONT[letter].split()):
            for col in range(5):
                if int(bits, 16) >> 4 - col & 1:
                    dots |= {(x0 + (i * 6 + col) * size + a, y0 + row * size + b) for a in range(size) for b in range(size)}
    return dots


def buttons(out, words):
    """One line per button; the frame around the letters is what lights up"""
    for name, colour in ("normal", (255, 255, 255, 255)), ("select", (255, 160, 0, 255)), ("press", (0, 255, 120, 255)):
        dots = set()
        for i, w in enumerate(words):
            dots |= text(w, 120, 120 + 80 * i, 8)
        png(f"{out}_{name}.png", 720, 480, lambda x, y: colour if (x, y) in dots else (0, 0, 0, 0))


def film(source, to):
    """Sets the flags of a film on a DVD: 23.976 pictures as 29.97, with every other one held for a third field"""
    d = bytearray(open(source, "rb").read())
    at, shown, group, here = 0, 0, 0, 0
    while (at := d.find(b"\0\0\1", at)) >= 0:
        kind = d[at + 3]
        if kind == 0xb3:
            d[at + 7] = d[at + 7] & 0xf0 | 4
        elif kind == 0xb8:
            group += shown
            shown = 0
        elif kind == 0:
            here = group + (d[at + 4] << 2 | d[at + 5] >> 6)
            shown += 1
        elif kind == 0xb5 and d[at + 4] >> 4 == 1:
            d[at + 5] &= ~8  # not a progressive sequence
        elif kind == 0xb5 and d[at + 4] >> 4 == 8:
            top, repeat = ((1, 1), (0, 0), (0, 1), (1, 0))[here % 4]
            d[at + 7] = d[at + 7] & 0x7d | top << 7 | repeat << 1
            d[at + 8] |= 0x80
        at += 4
    open(to, "wb").write(d)


if __name__ == "__main__":
    if sys.argv[1] == "buttons": buttons(sys.argv[2], sys.argv[3:])
    else: film(*sys.argv[2:])
