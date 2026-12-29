#!/bin/bash
# Usage: tests/disc/make.sh film.mp4 folder   Makes disc.iso: a DVD-Video disc without encryption, with menus, chapters, subtitles
# and sound tracks, from any film of 25 seconds or more. Needs ffmpeg, and Docker for the image in this folder.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); film=$1; out=$2; mkdir -p "$out"; cd "$out"
ff() { ffmpeg -v error -y "$@"; }
dvd() { docker run --rm --network=none -v "$PWD:/w" -w /w -e VIDEO_FORMAT=NTSC dvdtwo-dvdtools "$@"; }
V="-c:v mpeg2video -b:v 5M -maxrate 6500k -bufsize 1835k -pix_fmt yuv420p -g 15 -bf 2"
# Title 1: a film, 16:9, three sound tracks
ff -t 24 -i "$film" -map 0:v -vf "scale=720:480:flags=lanczos:out_color_matrix=bt601:out_range=tv,setsar=32/27" -r 24000/1001 $V -g 12 -aspect 16:9 -f mpeg2video f0.m2v &
ff -t 24 -i "$film" -map 0:a -c:a ac3 -b:a 448k -ar 48000 f1.ac3 &
ff -t 24 -i "$film" -map 0:a -c:a dca -strict -2 -b:a 768k -ar 48000 -ac 6 f2.dts &
ff -t 24 -i "$film" -map 0:a -ac 2 -ar 48000 -f s16be f3.lpcm &
# Title 2: interlaced video, 4:3, a bar that moves on every field
ff -f lavfi -i "color=c=0x204060:s=720x480:r=60000/1001:d=8,drawbox=x=0:y=300:w=720:h=4:color=white:t=fill[a];color=c=orange:s=40x240:r=60000/1001:d=8[b];[a][b]overlay=x='mod(n*6,720)':y=40,tinterlace=interleave_top,setfield=tff" \
   $V -flags +ildct+ilme -aspect 4:3 -r 30000/1001 -f mpeg2video i0.m2v &
ff -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=8" -ac 2 -c:a ac3 -b:a 192k i1.ac3 &
# Menus: one picture that stays, and one that moves with sound
ff -f lavfi -i "gradients=s=720x480:c0=0x102040:c1=0x602040:d=1:r=30000/1001:n=2:speed=0.00001" $V -aspect 16:9 -f mpeg2video m0.m2v &
ff -f lavfi -i "gradients=s=720x480:c0=0x104020:c1=0x204060:d=6:r=30000/1001:n=2:speed=0.05" $V -aspect 16:9 -f mpeg2video r0.m2v &
ff -f lavfi -i "sine=frequency=220:sample_rate=48000:duration=6" -ac 2 -c:a ac3 -b:a 192k r1.ac3 &
ff -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 1 -c:a ac3 -b:a 192k m1.ac3 &
python3 "$here/pictures.py" buttons main "PLAY" "CHAPTERS" "TITLE 2" &
python3 "$here/pictures.py" buttons root "PLAY" "CHAPTER 3" "SOUND 2" "BACK" &
wait
python3 "$here/pictures.py" film f0.m2v f.m2v
for n in 1 2; do
  { for ((t=1;t<24;t+=3)); do printf '%d\n00:00:%02d,000 --> 00:00:%02d,000\n%s %d\n\n' $t $t $((t+2)) "$([ $n = 1 ] && echo Legenda || echo Subtitle)" $t; done; } > s$n.srt
done
menu() {  # name, buttons, extra
  { echo '<subpictures><stream><spu start="00:00:00.00" '"$3"' force="yes" image="'$1'_normal.png" highlight="'$1'_select.png" select="'$1'_press.png">'
    for ((i=0;i<$2;i++)); do echo "<button name=\"b$i\" x0=\"112\" y0=\"$((112+80*i))\" x1=\"560\" y1=\"$((168+80*i))\" up=\"b$(((i+$2-1)%$2))\" down=\"b$(((i+1)%$2))\"/>"; done
    echo '</spu></stream></subpictures>'; } > $1.xml; }
menu main 3 ''; menu root 4 'end="00:00:05.90"'
for n in 1 2; do echo '<subpictures><stream><textsub filename="s'$n'.srt" font="DejaVuSans.ttf" fontsize="28" horizontal-alignment="center" vertical-alignment="bottom" fill-color="white" outline-color="black" movie-width="720" movie-height="480" movie-fps="29.97"/></stream></subpictures>' > s$n.xml; done
cat > disc.xml <<'X'
<dvdauthor dest="disc"><vmgm><fpc>g3=7; jump vmgm menu entry title;</fpc><menus lang="pt"><video format="ntsc" aspect="16:9"/><audio format="ac3"/>
<pgc entry="title"><pre>if (g5 == 1) { g5 = 0; button = 2048; }</pre><vob file="main.mpg" pause="inf"/>
<button name="b0">g0 = 1; jump title 1;</button><button name="b1">jump titleset 1 menu;</button><button name="b2">jump title 2;</button>
<post>jump cell 1;</post></pgc></menus></vmgm>
<titleset><menus lang="pt"><video format="ntsc" aspect="16:9"/><audio format="ac3"/>
<pgc entry="root"><vob file="root.mpg"/><button name="b0">jump title 1;</button><button name="b1">jump title 1 chapter 3;</button>
<button name="b2">audio = 1; g1 = g1 + 1; if (g1 gt 3) g1 = 0; jump title 1;</button><button name="b3">jump vmgm menu entry title;</button><post>jump cell 1;</post></pgc></menus>
<titles><video format="ntsc" aspect="16:9" widescreen="nopanscan"/><audio format="ac3" lang="en" channels="6"/><audio format="dts" lang="pt" channels="6"/><audio format="pcm" lang="en" channels="2"/>
<subpicture lang="pt"/><subpicture lang="en"/>
<pgc><pre>subtitle = 64; g2 = g2 + 1;</pre><vob file="film.mpg"><cell start="0" end="8" chapter="1"/><cell start="8" end="16" chapter="1"/><cell start="16" end="20" chapter="1">g4 = g4 + 5;</cell><cell start="20" end="-1" chapter="1" pause="2"/></vob>
<post>g5 = 1; call vmgm menu entry title;</post></pgc></titles></titleset>
<titleset><titles><video format="ntsc" aspect="4:3"/><audio format="ac3" lang="en"/><pgc><vob file="inter.mpg"/><post>call vmgm menu entry title;</post></pgc></titles></titleset></dvdauthor>
X
cat > in.sh <<'X'
set -e
# mplex takes three kinds of sound; the headers of LPCM are its own work
mplex -v 0 -f 8 -V -L 48000:2:16 -o film0.mpg f.m2v f1.ac3 f2.dts f3.lpcm
mplex -v 0 -f 8 -V -o inter.mpg i0.m2v i1.ac3
mplex -v 0 -f 8 -V -o main0.mpg m0.m2v m1.ac3
mplex -v 0 -f 8 -V -o root0.mpg r0.m2v r1.ac3
mkdir -p ~/.spumux; cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf ~/.spumux/
spumux -v 0 -s 0 s1.xml < film0.mpg > film1.mpg; spumux -v 0 -s 1 s2.xml < film1.mpg > film.mpg
spumux -v 0 main.xml < main0.mpg > main.mpg; spumux -v 0 root.xml < root0.mpg > root.mpg
dvdauthor -x disc.xml
genisoimage -quiet -dvd-video -udf -V DVDTWO -o disc.iso disc
X
[ ! -d disc ] || { echo "$out/disc exists: give a new folder"; exit 1; }
dvd bash in.sh 2>&1 | grep -viE "^(STAT|INFO)|^$" || true
ls -l disc.iso; ls -l disc/VIDEO_TS
