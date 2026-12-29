#!/bin/bash
# Usage: tests/disc_test.sh folder   What the player takes out of the disc from tests/disc/make.sh, against ffmpeg
set -euo pipefail
cd "$(dirname "$0")/.."; d=$1; mkdir -p build; t=$(mktemp -d); trap 'rm -r "$t"' EXIT
C="cc -g -Wall -Wextra -Werror -fsanitize=address,undefined"
$C tests/track_test.c src/dvd/track.c src/dvd/pack.c src/common/ac3.c src/common/dts.c -o build/track_test
V=$d/disc/VIDEO_TS/VTS_01_1.VOB
for s in 0x80 0x89 0xa2; do build/track_test "$V" $s > "$t/$s.raw"; build/track_test "$V" $s hole > "$t/$s.hole"; build/track_test "$V" $s late > /dev/null; done
ffmpeg -v error -y -i "$d/f1.ac3" -c copy -f spdif "$t/1"; ffmpeg -v error -y -i "$d/f2.dts" -c copy -f spdif "$t/2"
ffmpeg -v error -y -f s16be -ar 48000 -ac 2 -i "$d/f3.lpcm" -f s16le "$t/3"
python3 - "$t" <<'P'
import sys, os
t = sys.argv[1]; S = 6144
for name, ref, unit in ("0x80", "1", 6144), ("0x89", "2", 2048), ("0xa2", "3", 6144):
    a, b = (open(os.path.join(t, n), "rb").read() for n in (name + ".raw", ref))
    n = min(len(a), len(b)) // unit * unit
    # ffmpeg writes the length of DTS in its own way; nothing else may differ
    assert n > 20 * 192000 and a[:n] == b[:n], (name, len(a), len(b), next(i for i in range(n) if a[i] != b[i]))
    h = open(os.path.join(t, name + ".hole"), "rb").read()
    assert h[:4 * 192000 // S * S - S] == a[:4 * 192000 // S * S - S]
    assert h[7 * 192000 // S * S:9 * 192000 // S * S] == a[7 * 192000 // S * S:9 * 192000 // S * S], name + ": sound after a hole is not at its time"
    x = 12 * 192000 // S * S; k = a[x:x + S]
    late = h.find(k) - x
    assert late == 10 * 192000 // S * S or abs(late - 10 * 192000) <= unit // 2, (name, late / 192000)
    print(name, "ok:", n // S, "slots like ffmpeg's; after a jump of 10 s sound is", late / 192000, "s later")
P
