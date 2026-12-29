# decode_check.py clip.m2v out.mb : what decode_check.elf decoded in an emulator, against ffmpeg
import subprocess, sys
import numpy as np
clip, out = sys.argv[1:3]
w, h = map(int, subprocess.run(["ffprobe", "-v", "error", "-f", "mpegvideo", "-show_entries", "stream=width,height", "-of", "csv=p=0:s=x", clip], capture_output=True, text=True, check=True).stdout.strip().split("x"))
kinds = subprocess.run(["ffprobe", "-v", "error", "-f", "mpegvideo", "-show_entries", "frame=pict_type", "-of", "csv=p=0", clip], capture_output=True, text=True, check=True).stdout.replace(",", "").split()
ref = np.frombuffer(subprocess.run(["ffmpeg", "-v", "error", "-f", "mpegvideo", "-i", clip, "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-"], capture_output=True, check=True).stdout, np.uint8).reshape(-1, w * h * 3 // 2)
W, H = (w + 15) // 16, (h + 15) // 16
got = np.fromfile(out, np.uint8).reshape(-1, W * H, 384)
print(len(got), "pictures decoded,", len(ref), "by ffmpeg")
assert 0 <= len(ref) - len(got) <= 1  # the last one may stay in the decoder
def plane(blocks, n): return blocks.reshape(H, W, n, n).transpose(0, 2, 1, 3).reshape(H * n, W * n)
worst = {}
for g, r, k in zip(got, ref, kinds):
    n = w * h
    for name, a, b in (("brightness", plane(g[:, :256], 16)[:h, :w], r[:n].reshape(h, w)),
                       ("colour", np.stack([plane(g[:, 256:320], 8), plane(g[:, 320:], 8)])[:, :h // 2, :w // 2], r[n:].reshape(2, h // 2, w // 2))):
        d = np.abs(a.astype(int) - b)
        worst.setdefault((name, k), []).append((d.mean(), d.max(), (d > 8).mean() * 100))
for key in sorted(worst): v = np.array(worst[key]); print("%-10s in %s pictures (%2d): off by %.3f on average, %3d at most, %.3f%% by more than 8" % (*key, len(v), v[:, 0].mean(), v[:, 1].max(), v[:, 2].mean()))
assert all(v[1] <= 8 for vs in worst.values() for v in vs)
print("ok")
