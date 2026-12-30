#!/bin/bash
# Makes a self-contained PS2 ELF with 10 seconds of synthetic 5.1 noise.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
ffmpeg -v error -f lavfi -i 'anoisesrc=r=288000:d=10:seed=42:a=0.25' -f f32le - | \
    ffmpeg -v error -y -f f32le -ar 48000 -channel_layout '5.1(side)' -i - -c:a ac3 -b:a 448k build/clip.ac3
docker build -q -t dvdtwo-ps2 tools > /dev/null
docker run --rm --network=none -u "$(id -u):$(id -g)" -v "$PWD:/project:ro" -v "$PWD/build:/out" -w /out dvdtwo-ps2 sh -ec '
mips64r5900el-ps2-elf-gcc -D_EE -O2 -G0 -mno-abicalls -fno-pic -Wall -Wextra -Werror \
    -I$PS2SDK/ee/include -I$PS2SDK/common/include -T$PS2SDK/ee/startup/linkfile \
    -Wl,-zmax-page-size=128 -L$PS2SDK/ee/lib /project/tests/ac3_bench.c \
    /project/src/common/ac3dec.c /project/src/common/ac3.c -o ac3-bench.elf -ldebug -lm
mips64r5900el-ps2-elf-strip ac3-bench.elf'
