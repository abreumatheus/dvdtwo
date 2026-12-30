#!/bin/bash
# Usage: ./build.sh   Writes build/dvd.elf. With DEFS=-DSTATS, a line of numbers on the film; with DEFS=-DLOG, a log for emulators
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
docker build -q -t dvdtwo-ps2 tools > /dev/null  # PS2SDK, at a fixed version
docker run --rm --network=none -u "$(id -u):$(id -g)" -v "$PWD/src:/src:ro" -v "$PWD/build:/out" -e DEFS="${DEFS:-}" dvdtwo-ps2 sh -ec '
cp -R /src /tmp/src; cd /tmp/src/iop; make -s -C sound sound.irx
cd ../ee; I="$PS2SDK/iop/irx"; cp ../iop/sound/sound.irx "$I/sio2man.irx" "$I/padman.irx" "$I/rmman.irx" "$I/rmman2.irx" .
T=mips64r5900el-ps2-elf-
${T}gcc -mno-abicalls -fno-pic -c modules.S -o modules.o
F="-D_EE -O2 -mno-abicalls -fno-pic -I$PS2SDK/ee/include -I$PS2SDK/common/include"
# SMS keeps small data next to $gp; its assembly only works like that
${T}gcc $F -G8192 -mgpopt -w -c mpeg/libmpeg.c -o libmpeg.o
${T}gcc $F -G8192 -c mpeg/libmpeg_core.S -o libmpeg_core.o 2>&1 | grep -v "Warning: used\|Assembler messages" || true
${T}gcc $F -G0 -Wall -Wextra -Werror $DEFS -T$PS2SDK/ee/startup/linkfile -Wl,-zmax-page-size=128 -fno-lto -L$PS2SDK/ee/lib \
  ../dvd/*.c ../common/dts.c ../common/ac3.c ../common/ac3dec.c ../common/ps.c ../common/remote.c pad.c sound.c util.c denoise.S libmpeg.o libmpeg_core.o modules.o \
  -o /out/dvd.elf -lgraph -ldma -ldebug -lpatches -lpad -lrm -lcdvd -lm
${T}strip /out/dvd.elf
'
ls -l build/dvd.elf
