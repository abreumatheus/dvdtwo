"""Check the EE filter against the same clip with MPEG_Filter disabled.
Usage: python3 tests/denoise_check.py original.mb filtered.mb 720 480 0
The last argument is TEST_DENOISE (0 for frames, 1 for fields).
"""
import sys
import numpy as np


def reference(y, fields):
    # Threshold in source Y units. Zero padding disables filtering along
    # the outer edge, including both lines of an interlaced pair.
    step = 2 if fields else 1
    p = np.pad(y.astype(np.int16), ((step, step), (1, 1)))
    centre = p[step:-step, 1:-1]
    delta = np.stack([p[step:-step, :-2], p[step:-step, 2:],
                      p[:-2 * step, 1:-1], p[2 * step:, 1:-1]]) - centre
    keep = (centre <= 16) | (centre >= 235) | (np.abs(delta).max(0) >= 8)
    total = delta.sum(0)
    change = np.sign(total) * ((np.abs(total) + 4) // 8)
    return np.where(keep, centre, centre + change)


if __name__ == '__main__':
    width, height, fields = map(int, sys.argv[3:])
    assert fields in (0, 1) and width % 16 == height % 16 == 0
    src, dst = [np.memmap(path, np.uint8, 'r').reshape(-1, height // 16, width // 16, 384)
                for path in sys.argv[1:3]]
    assert src.shape == dst.shape
    changed = 0
    for i, (a, b) in enumerate(zip(src, dst)):
        assert np.array_equal(a[..., 256:], b[..., 256:]), f"chroma changed in frame {i}"
        y, out = [v[..., :256].reshape(height // 16, width // 16, 16, 16).transpose(0, 2, 1, 3)
                  .reshape(height, width) for v in (a, b)]
        np.testing.assert_array_equal(out, reference(y, fields), err_msg=f"frame {i}")
        changed += np.count_nonzero(y != out)
    print(f"{len(src)} pictures match, {changed} luma samples adjusted")
