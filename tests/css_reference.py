#!/usr/bin/env python3
"""Slow CSS descrambler written literally from [H]:
Charles M. Hannum, "A Mathematical Description of the CSS Cipher",
https://www.cs.cmu.edu/~dst/DeCSS/Gallery/hannum-pal.html

Usage: reference.py           check the four values of the brief
       reference.py vectors N print N random cases: key sector descrambled (hex)
"""
import hashlib, random, sys


def r(b):  # [H]: reverses the bits in an 8-bit byte
    return int(f"{b:08b}"[::-1], 2)


def pal(i):  # [H]: a is the lowest input bit, A the lowest output bit; ! inverts one bit
    a, b, c, d, e, f, g, h = [(i >> n) & 1 for n in range(8)]
    n = lambda v: v ^ 1
    A = n(a & b) ^ d
    B = n(e & f) ^ g
    C = n(A & B) ^ f
    D = n(A & B) ^ b
    E = n(a & b) ^ c
    F = n(e | f) ^ h
    G = n(E & F) ^ a
    H = n(E | F) ^ e
    return A | B << 1 | C << 2 | D << 3 | E << 4 | F << 5 | G << 6 | H << 7


p = [pal(i) for i in range(256)]


def descramble(k, s):
    k_ = [r(k[n] ^ s[84 + n]) for n in range(5)]
    l = k_[1] | (1 << 8) | (k_[0] << 9)
    m = k_[4] | (k_[3] << 8) | ((k_[2] & 0b00011111) << 16) | (1 << 21) | ((k_[2] & 0b11100000) << 17)
    x = 0
    out = list(s[:128])
    for n in range(128, 2048):
        l_ = l ^ (l >> 14)
        l = ((l >> 8) ^ (l_ << 9) ^ (l_ << 12) ^ (l_ << 15)) & 0x1FFFF   # l kept to 17 bits
        m_ = m ^ (m >> 3) ^ (m >> 4) ^ (m >> 12)
        m = ((m >> 8) ^ (m_ << 17)) & 0x1FFFFFF                         # m kept to 25 bits
        x = ((~(l >> 9)) & 0xFF) + (m >> 17) + (x >> 8)                   # ! inverts all 8 bits
        out.append(p[s[n]] ^ (x & 0xFF))
    return bytes(out)


def check():
    assert sorted(p) == list(range(256)), "PAL is not a permutation"
    rows = [
        ("0000000000", "0000000000", "acab88df1d99887ae28e1f1d4eb5f7ac", "e58ed1efdabf74be57a7df7e3c88a4379f0998975a2f1af6d91b3d3fe15fe9c7"),
        ("123456789a", "0000000000", "a451641d140fe5b56f62885646a5c01d", "9a604dcbd475414d7c465286f1c89a98a8d46b9f39a4f84f099fe4b837dce83f"),
        ("123456789a", "a1b2c3d4e5", "be9da36476ecb458225b40bb515aa7a4", "a55b5d0ca5d2350aa7755de7ee975e73108af04f5c07444b83d111b838d1de18"),
        ("ffffffffff", "0102030405", "0c1a6d03b7cfaf6a518497e9e5573861", "fdf955f394ae61bb10cf33b2867d026dfd84d9b919ec92749de6adfb51f465a6"),
    ]
    for key, seed, first, sha in rows:
        s = bytearray(2048)
        s[0:4] = b"\x00\x00\x01\xba"; s[14:18] = b"\x00\x00\x01\xe0"; s[20] = 0xB0
        s[84:89] = bytes.fromhex(seed)
        for n in range(128, 2048):
            s[n] = n & 255
        d = descramble(bytes.fromhex(key), s)
        assert d[128:144].hex() == first, (key, seed, d[128:144].hex())
        assert hashlib.sha256(d[128:]).hexdigest() == sha, (key, seed)
    print("reference.py: PAL is a permutation, 4 values match")


if __name__ == "__main__":
    if sys.argv[1:2] == ["vectors"]:
        rnd = random.Random(1)
        for _ in range(int(sys.argv[2])):
            k, s = rnd.randbytes(5), rnd.randbytes(2048)
            print(k.hex(), s.hex(), descramble(k, s).hex())
    else:
        check()
