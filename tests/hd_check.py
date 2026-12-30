# hd_check.py state.p2s method lines wide interlaced [out.png] : what hd_check.elf drew in an emulator, against the same filters here
import subprocess, sys
from functools import lru_cache
import numpy as np
state, method, height, wide, interlaced = sys.argv[1], *map(int, sys.argv[2:6])
g = subprocess.run(["unzip", "-p", state, "GS.bin"], capture_output=True, check=True).stdout
B = [[0,1,4,5,16,17,20,21],[2,3,6,7,18,19,22,23],[8,9,12,13,24,25,28,29],[10,11,14,15,26,27,30,31]]
C = [[0,1,4,5,8,9,12,13],[2,3,6,7,10,11,14,15]]
SIZE = 4 << 20
def image(vram, page, width, w, h):  # 32-bit pixels, in the chip's own order
    y, x = np.mgrid[0:h, 0:w]
    block = np.array(B)[y % 32 // 8, x % 64 // 8]
    at = (page + y // 32 * width + x // 64) * 2048 + block * 64 + y % 8 // 2 * 16 + np.array(C)[y % 2, x % 8]
    return vram[at].copy().view(np.uint8).reshape(h, w, 4)[:, :, :3].astype(int)
# The test picture
seed, picture = 1, np.zeros((576, 720, 3), int)
yy, xx = np.mgrid[0:576, 0:720]
r = np.zeros(576 * 720, int)
for i in range(576 * 720):
    seed = (seed * 1103515245 + 12345) & 0xffffffff
    r[i] = seed >> 16 & 255
picture[:, :, 0] = r.reshape(576, 720)
picture[:, :, 1] = (xx // 5 + yy // 3 & 1) * 255
picture[:, :, 2] = (xx + yy) * 255 // (720 + 576)
picture[32:80, :336, 0] = np.tile([128, 185, 48, 185, 128, 71, 208, 71], 42)
picture[200:260, 300:420] = 0
# Where the memory of the chip is in the state: look for the picture's first pixels
word = lambda x, y: int(picture[y, x, 0] | picture[y, x, 1] << 8 | picture[y, x, 2] << 16 | 0x80000000).to_bytes(4, "little")
key = b"".join(word(x, y) for x, y in [(0,0),(1,0),(0,1),(1,1),(2,0),(3,0),(2,1),(3,1)])
at = g.find(key)
assert at >= 0, "the picture is not in the memory of the chip"
vram = np.frombuffer(g[at - 255 * 8192:at - 255 * 8192 + SIZE], np.uint32)
assert (image(vram, 255, 12, 720, height) == picture[:height]).all(), "the picture did not arrive whole"
got = image(vram, 0, 15, 960, 540)
if wide and method in (0, 3):
    # The captured framebuffer is before scanout. Model the two read circuits
    # after measuring the fundamental over whole periods away from the borders.
    def amplitude(row, f):
        return abs(np.mean(row * np.exp(-2j * np.pi * f * np.arange(len(row)))))
    freq = .375 * 720 / 960
    ratio = amplitude(got[56 * 540 // height, 32:416, 0], freq) / amplitude(picture[56, :336, 0], .375)
    contrast = ratio * np.cos(np.pi * freq / 2) ** 2
    print("fine horizontal contrast after modelled scanout: %.1f%%" % (100 * contrast))
    assert abs(contrast - (.949 if method == 3 else .883)) < .02
def kernel(x):
    x = np.abs(x)
    if method == 3: return np.where(x < 4, np.sinc(x) * np.sinc(x / 4), 0)
    if method == 0: return np.where(x < 3, np.sinc(x) * np.sinc(x / 3), 0)
    if method == 1: return np.where(x < 1, (x - 2) * x * x + 1, np.where(x < 2, ((5 - x) * x - 8) * x + 4, 0))
    return np.maximum(1 - x, 0)
@lru_cache(None)
def tuned(offset):  # Lanczos for the columns: see scale_columns()
    f = np.linspace(0, .5, 201)[:141]
    t = np.exp(2j * np.pi * f * offset) / np.cos(np.pi * .375 * f) ** 2
    a = np.exp(2j * np.pi * np.outer(f, np.arange(-2, 4)))
    return np.linalg.lstsq(np.vstack([a.real, a.imag, 1e3 * np.ones(6)]), np.concatenate([t.real, t.imag, [1e3]]), rcond=None)[0]
@lru_cache(None)
def detail(offset):
    # Fit the displayed signal to a fractional shift with unity DC gain.
    # Constrain the steps just outside the central pair if they ring too much.
    f = np.linspace(0, .375, 151)
    taps = np.arange(-3, 5)
    a = np.exp(2j * np.pi * np.outer(f, taps - offset)) * np.cos(np.pi * .375 * f[:, None]) ** 2
    a = np.vstack([a.real, a.imag, 1e3 * np.ones(8)])
    b = np.r_[np.ones_like(f), np.zeros_like(f), 1e3]
    for side in (taps < 0, taps > 1):
        if np.linalg.lstsq(a, b, rcond=None)[0][side].sum() < -.155:
            a, b = np.vstack([a, 1e3 * side]), np.r_[b, -155]
    return np.linalg.lstsq(a, b, rcond=None)[0]
def resize(p, centre, columns=False):  # along the first axis
    base = np.floor(centre).astype(int)
    out = 0
    taps = range(-3, 5) if method == 3 else range(-2, 4)
    weights = [kernel(base + t - centre) for t in taps]
    if columns and method == 0: weights = np.array([tuned(o) for o in centre - base]).T
    if columns and method == 3: weights = np.array([detail(o) for o in centre - base]).T
    for t, w in zip(taps, weights): out = out + p[np.clip(base + t, 0, len(p) - 1)] * (w / sum(weights))[:, None, None]
    return np.clip(out, 0, 255)
def ideal(odd, field):
    centre = (2 * np.arange(540) + odd + .5) * height / 1080 - .5
    p = picture[:height]
    if interlaced: p, centre = p[field::2], (centre - field) / 2
    p = resize(p, centre).transpose(1, 0, 2)
    if wide: return resize(p, (np.arange(960) + .5) * .75 - .5, True).transpose(1, 0, 2)
    return np.pad(p, ((120, 120), (0, 0), (0, 0))).transpose(1, 0, 2)
kinds = [(o, f) for o in (0, 1) for f in ((0, 1) if interlaced else (0,))]
off = np.array([np.abs(got - ideal(o, f)).mean(axis=(1, 2)) for o, f in kinds])
best = off.argmin(0)
runs = [(kinds[best[0]], 0)] + [(kinds[best[i]], i) for i in range(1, 540) if best[i] != best[i - 1]]
print("lines are of [odd field, source field] from line:", runs, " mean difference %.2f, worst line %.2f" % (off.min(0).mean(), off.min(0).max()))
d = got - np.choose(best[:, None, None], [ideal(o, f) for o, f in kinds])
print("per colour, noise / edges / slope: mean %s rms %s" % (d.mean((0, 1)).round(2), np.sqrt((d ** 2).mean((0, 1))).round(2)))
if len(sys.argv) > 6:
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "960x540", "-i", "-", sys.argv[6]], input=got.astype(np.uint8).tobytes(), check=True)
x = (np.array([310, 410]) * 4 // 3 if wide else np.array([430, 530]))
black = got[210 * 540 // height:250 * 540 // height, x[0]:x[1]]
print("black is", black.min(), "to", black.max())
assert not black.any()
assert off.min(0).max() < 3 and len(runs) <= (5 if interlaced else 3)
print("ok")
