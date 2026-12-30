# dvdtwo

A DVD player for the PlayStation 2. It plays DVD-Video discs in the console's own drive, with their menus, and upscales them to
1080i with a tuned Lanczos filter on the graphics chip. Choose stereo for TV speakers or pass surround sound through to a receiver.

![dvdtwo playing Tears of Steel in 1080i: a man with a robotic eyepiece, and a woman behind him](docs/img/eye.png)

**[Download the latest release](https://github.com/abreumatheus/dvdtwo/releases/latest)**, or [build it yourself](#building).

## What it does

- Plays DVD-Video discs: bought ones from any region, and ones you burn yourself. Menus, titles, chapters, camera angles, sound tracks
  and subtitles all work.
- 1080i over component cables, upscaled on the graphics chip with a tuned Lanczos filter. [Here is how](#how-the-upscaling-works).
- Dolby Digital and DTS go to a receiver over optical by default. Hold SELECT and press R2 to mix Dolby Digital down to
  stereo on the PS2. Stereo PCM plays through both the analogue outputs and the optical port.
- Decrypts CSS-protected discs by itself, from the sectors on the disc. It needs no drive authentication and no region.
- No region lock.
- NTSC and PAL discs, 16:9 and 4:3, film and interlaced video.
- Pause, 10 second and 1 minute jumps, and chapter skips, with a controller or the [DVD remote control](#with-the-dvd-remote-control).
- While a film plays you can change the upscaling, the interlacing, the order of the fields and the position of the picture.

The PS2's own DVD player shows discs at 480i or 480p, and leaves the rest to your TV. dvdtwo makes the full 1920 x 1080 picture on the
console, with a filter that is tuned for the graphics chip.

| Plain bilinear scaling | dvdtwo, tuned Lanczos |
|---|---|
| ![The eyepiece, scaled with bilinear: soft edges](docs/img/eye-bilinear.png) | ![The eyepiece, upscaled by dvdtwo: sharper rims and screws](docs/img/eye-lanczos.png) |
| ![A door and a window on the canal, scaled with bilinear](docs/img/street-bilinear.png) | ![The same door and window, upscaled by dvdtwo: the lattice and the frames are crisper](docs/img/street-lanczos.png) |
| ![A face and a beard, scaled with bilinear](docs/img/lab-bilinear.png) | ![The same face, upscaled by dvdtwo: more detail in the beard and the skin](docs/img/lab-lanczos.png) |

Frames from [Tears of Steel](https://mango.blender.org), encoded as on a DVD and upscaled by dvdtwo in PCSX2, then read back from the
graphics chip's memory. Crops at full size, from the 1920 x 1080 picture. The whole frames:
[eye](docs/img/eye.png), [street](docs/img/street.png), [lab](docs/img/lab.png).

## What you need

- A PlayStation 2 that runs homebrew, for example with Free McBoot, and a way to start an ELF file, like wLaunchELF and a USB drive.
- Component cables, and a TV that takes 1080i over component. Composite, S-video and RGB cables don't carry 1080i.
- For surround sound, an optical cable to a receiver that decodes Dolby Digital and DTS. For TV speakers, connect the red and
  white audio plugs and use SELECT + R2 for Dolby Digital. DTS still needs a receiver.

## Starting dvdtwo

1. Copy `dvd.elf` to a USB drive formatted as FAT32.
2. Plug the drive into the PS2 and open `mass:/dvd.elf` in wLaunchELF.
3. When it says "Waiting for a disc...", put in a DVD.
4. The disc starts as it would in any player: with its first menu, or straight into the film.

When the disc ends, it says "The end.". Press START to go back to the PS2's menu.

## Buttons

| Button | In a film | In a menu |
|---|---|---|
| D-pad left, right | 10 seconds back, ahead | Moves |
| D-pad down, up | 1 minute back, ahead | Moves |
| X, START | Pause, play | Chooses |
| L1, R1 | Chapter back, ahead | |
| L2, R2 | 10 seconds back, ahead | |
| Triangle | The disc's menu | Back to the film |
| Square | Next sound track | |
| Circle | Next subtitles, or none | |

With SELECT held:

| Button | Changes |
|---|---|
| Square | Cycle through Lanczos (default), Detail, Sharp and Smooth |
| Circle | Interlacing: as the disc says, always film, always video |
| L2 | Toggle noise reduction for new pictures. Off at startup |
| L1 | The order of the fields, if movement looks jagged or shakes |
| D-pad | The position of the picture |
| R2 | Dolby Digital output, switching between stereo and optical passthrough. Resets to passthrough when you restart dvdtwo |
| R1 | A line of numbers: how fast pictures are decoded and drawn, and how full the disc buffer is |
| Triangle | The disc's title menu |
| X | Camera angle |

### With the DVD remote control

The PS2's DVD remote control works too. Remotes that came with a receiver, like the SCPH-10150, need it in a controller port on
consoles before SCPH-50000: in port 2 you can keep a controller in port 1. Later consoles have a receiver inside.

| Button | What it does |
|---|---|
| PLAY, PAUSE | Play; pause or play |
| STOP | Pause |
| PREV, NEXT | Chapter back, ahead |
| SCAN back, ahead | 10 seconds back, ahead |
| Arrows, ENTER | As the D-pad; chooses in a menu |
| MENU, TITLE | The disc's menu, its title menu. In a menu, back to the film |
| RETURN | From a menu back to the film |
| AUDIO, SUBTITLE, ANGLE | Next sound track, subtitles or camera angle |
| DISPLAY | The line of numbers |
| SELECT, then another button | As with SELECT held on a controller. Press the second one within 5 seconds |

The other PS2 buttons do the same as on a controller. The numbers, SLOW, PROGRAM, SHUFFLE, REPEAT, A-B, TIME and CLEAR do nothing.

## If something goes wrong

| What happens | What to try |
|---|---|
| Nothing on the TV | The TV has to take 1080i over component. Check that the cables are component, and that the TV is on that input |
| "This is not a DVD film." | The disc is not DVD-Video: for example a data DVD, a VCD or a game |
| "Can't decrypt this disc." | dvdtwo found no key for that part of the disc. [Open an issue](https://github.com/abreumatheus/dvdtwo/issues) with the name and edition of the film |
| "The disc can't be read here." | The drive couldn't read a part of the disc, even after trying again. Clean the disc. If you burned it, burn it again at a lower speed |
| Movement looks jagged, or shakes up and down | Hold SELECT and press L1, to swap the order of the fields. If it is still there, try SELECT and Circle |
| The picture is off centre, or cut off at an edge | Hold SELECT and move it with the D-pad |
| The picture stutters | Turn off noise reduction if enabled. Hold SELECT and press Square until you see Sharp or Smooth. dvdtwo does this by itself when the graphics chip falls behind |
| No sound | For Dolby Digital on TV speakers, hold SELECT and press R2. For DTS or MPEG audio, press Square to select a Dolby Digital or PCM track |
| The sound is late | Use the sound delay in the settings of the receiver. If the sound is early instead, build with a picture delay: see [Building](#building) |

Something else? [Open an issue](https://github.com/abreumatheus/dvdtwo/issues) with your console model and the film.

## Support

dvdtwo is free and open source. If you enjoy it, you can [buy me a coffee](https://ko-fi.com/matheusabreu).

## More

[disctwo](https://github.com/abreumatheus/disctwo) is a music player for the PlayStation 1, by the same author. It plays FLAC, MP3
and WAV files from a CD-R, and audio CDs, with cover art on the TV.

## Building

You need Docker.

    ./build.sh                              # build/dvd.elf
    DEFS=-DSOUND_DELAY=40 ./build.sh        # the pictures 40 ms later, for a receiver that is slower than the TV
    DEFS=-DLOG ./build.sh                   # a log, for an emulator

`build.sh` makes the Docker image `dvdtwo-ps2` from `tools/Dockerfile`: PS2SDK, at a fixed version.

| Folder | Contents |
|---|---|
| `src/dvd` | The player: navigation, menus and subtitles, sound tracks, CSS decryption, and the upscaling |
| `src/ee` | Controller, remote control and sound on the main processor, and the MPEG-2 decoder of SMS in `src/ee/mpeg` |
| `src/iop/sound` | The sound module on the I/O processor: optical and analogue output |
| `src/common` | Dolby Digital, DTS and the optical output, shared by both processors, and the codes of the remote control |
| `tests` | Tests on the computer, and a maker of test discs |
| `tools` | The Docker image for building |
| `docs` | The web page |
| `build` | All output (not versioned) |

## Tests

    cc tests/scale_test.c src/dvd/scale.c -lm -o build/scale_test && build/scale_test
    cc tests/remote_test.c src/common/remote.c -o build/remote_test && build/remote_test
    python3 tests/css_reference.py vectors 1000 > build/css_vectors.txt
    cc -O2 -Wall -Wextra -Werror -std=c99 -fsanitize=address,undefined tests/css_test.c -o build/css_test && build/css_test build/css_vectors.txt
    cc -fsanitize=address,undefined tests/optical_test.c src/common/optical.c src/common/ac3.c src/common/dts.c -o build/optical_test
    build/optical_test film.ac3 out.spdif    # film.ac3: any Dolby Digital file

To check the R5900 noise filter, run the same clip with `tests/decode_check.c` twice. For the second build,
link `src/dvd/denoise.c` and `src/ee/denoise.S` and compile the test with `-DTEST_DENOISE=0` for film or
`-DTEST_DENOISE=1` for interlaced video. For a 720×480 film compare the two dumps with
`python3 tests/denoise_check.py original.mb filtered.mb 720 480 0`.

To measure the stereo decoder on a PS2, run `tests/ac3_bench.sh` with Docker and FFmpeg installed. Start
`build/ac3-bench.elf` from a USB drive. It decodes ten seconds of synthetic 5.1 noise at 448 kbps and shows the average
and slowest frame as a percentage of the 32 ms available. This measures decoding alone. To check playback with video,
hold SELECT and press R1 in the player and watch the audio gap counter.

To make a disc for testing, with menus, three kinds of sound, subtitles, film and video, from any film of 25 seconds or more:

    docker build -t dvdtwo-dvdtools tests/disc
    tests/disc/make.sh film.mp4 build/disc   # build/disc/disc.iso, to burn on a DVD-R

With that disc:

    tests/disc_test.sh build/disc
    docker run --rm -v "$PWD:/w" -w /w dvdtwo-dvdtools sh -c 'gcc -g -O2 tests/dvd_test.c src/dvd/dvd.c -l:libdvdnav.a -ldvdread -lpthread -o /tmp/t && /tmp/t build/disc/disc.iso'

The last one walks through the disc's menus with random buttons, and compares where dvdtwo goes with where libdvdnav goes.

## How the upscaling works

The graphics chip has 4 MB of memory. A 1920 x 1080 picture doesn't fit, let alone one to show while the next is being made. So dvdtwo
draws each field anew, 60 times a second: 960 x 540, in 18 strips of 30 lines that follow just behind the TV's beam. The chip's two
read circuits show each of the 960 columns twice, half a pixel apart, and make 1920 columns out of them.

- Optional noise reduction (SELECT + L2) runs before scaling and before subtitles. It adjusts brightness only where all four
  neighbours are within seven luma levels. It leaves black, white, colour samples and MPEG reference pictures alone.
  Interlaced video uses neighbours in the same field. It can soften faint texture and film grain. It takes about 6 ms
  per 720×480 picture in PCSX2 and works with any scaling method.
- A field is drawn in two passes: first the lines, from 480 or 576 to 540 at that field's place, then the columns, from 720 to 960.
  4:3 discs are shown 1440 wide, in the middle.
- Each strip uses one DMA chain for both passes. The first tap is a direct copy. Each remaining tap blends in a weighted
  difference between two colours. Flat areas keep their brightness and black stays black. The player compensates for the
  chip rounding each blend down.
- The vertical weights repeat every 9 output lines for NTSC and every 15 for PAL. The horizontal weights repeat every four
  columns, so the graphics chip reuses one 64-pixel row across the screen.
- **Lanczos**, the default, has three lobes: six taps. Across, it is tuned. The two read circuits half a pixel apart blur the columns
  a little, so the weights for the columns are fitted to make up for it, up to 70% of the finest detail. At 3/4 of the finest detail, 88%
  of the contrast comes through, against 73% without the tuning.
- **Detail** uses eight taps in each direction, with Lanczos4 vertically and a custom horizontal filter that limits halos while
  compensating for the two read circuits. At the same test frequency the model predicts 95% contrast. Try it on clean discs
  with SELECT + Square. It can make grain and compression noise more visible and needs more time on the graphics chip.
- **Sharp** uses a four-tap cubic filter and **Smooth** uses two-tap linear interpolation. If the beam overtakes the drawing
  more than 5 times a second for two seconds in a row, the player steps down from Detail to Lanczos, Lanczos to Sharp, or Sharp to Smooth.
- `tests/hd_check.py` compares the graphics chip’s output in PCSX2 with the same filters in floating point and checks that
  the black patch stays at zero.

| Lanczos | Sharp | Smooth |
|---|---|---|
| ![The eyepiece with Lanczos](docs/img/mode-lanczos.png) | ![The eyepiece with Sharp](docs/img/mode-sharp.png) | ![The eyepiece with Smooth](docs/img/mode-smooth.png) |

`src/dvd/scale.c` works out the weights, `src/dvd/hd.c` draws, and `tests/scale_test.c` checks the filters on the computer.

## How the decryption works

CSS scrambles many of a film's sectors, with a 40-bit key for each part of the disc. A licensed player gets the keys from the drive.
dvdtwo works them out from the scrambled sectors instead, so it needs nothing from the drive.

- Some sectors start with something predictable before the scrambled part: runs of repeated bytes, the steps of a picture's quantiser
  matrix, or the header of a group of pictures. dvdtwo guesses what comes next, and from that it finds the key in 2^16 tries.
- It looks forwards first, then backwards too, never outside the part of the disc being played.
- Every guess must fit at least 48 bits that weren't used to find the key. A wrong key comes out less than once in 2^27 searches.

`src/dvd/css.c` was written in a clean room, from two published papers and nothing else. None of it comes from libdvdcss or another
implementation.

- **[A Mathematical Description of the CSS Cipher](https://www.cs.cmu.edu/~dst/DeCSS/Gallery/hannum-pal.html)**, by Charles M. Hannum,
  in David S. Touretzky's Gallery of CSS Descramblers. It gives the cipher as a handful of equations instead of code. The key is mixed
  with five bytes of the sector and bit-reversed, and starts two shift registers, of 17 and 25 bits. Their output is added up, byte by
  byte, with the carry going on to the next byte. Each scrambled byte goes through an 8-bit substitution, given as eight logic equations,
  and is XORed with that sum. dvdtwo descrambles with these equations as they are, and makes the substitution's table from them when it
  starts, instead of carrying one. `tests/css_reference.py` is the same, written out literally in Python, to check it against.
- **[Cryptanalysis of Contents Scrambling System](https://www.cs.cmu.edu/~dst/DeCSS/FrankStevenson/analysis.html)**, by Frank A.
  Stevenson, November 1999. It shows that CSS is far weaker than its 40-bit keys: given a few bytes of what the cipher put out, guess the
  16 unknown bits of the short register, and the long register follows from the difference. Checking a few more bytes tells the right
  guess, so 2^16 tries find the key, instead of 2^40. dvdtwo uses only that attack, section 2 of the paper, run backwards through
  Hannum's equations from what it guessed of the plaintext. The paper's other attacks, on the disc key and on the player keys, aren't
  needed, because dvdtwo never asks the drive for keys.

## Limits

- MPEG sound tracks are silent. Pick another track with Square.
- PCM: only the first two channels, at 16 bits. 96 kHz tracks play at 48 kHz.
- 1080i only, over component. The PS2 has no 1080p.
- Where a film stops in the middle on a still picture, one or two pictures can be lost.
- Subtitles whose colours change along the line, as in karaoke, keep their first colours.
- Discs only. dvdtwo doesn't play files or disc images from a USB drive.
- Decryption has been checked on one bought disc so far.

## Licence

[MIT](LICENSE), except the third-party code below, which keeps its own licence.

## Third-party code

| Project | Author | Licence | Used for |
|---|---|---|---|
| [SMS](https://github.com/ps2dev/ps2sdk)<br>`src/ee/mpeg` | Eugene Plotnikov | [AFL 2.0](src/ee/mpeg/LICENSE) | The MPEG-2 decoder, changed for DVDs. The changes are listed at the top of `libmpeg.c` |
| [PS2SDK](https://github.com/ps2dev/ps2sdk)<br>not in this repository | PS2DEV | AFL 2.0 | Linked into the player: graphics, DMA, disc drive, controller, and the font of the messages on screen. Its controller modules are inside `dvd.elf` |
| [gsKit](https://github.com/ps2dev/gsKit)<br>not in this repository | PS2DEV | AFL 2.0 | The 1080i timing values in `src/dvd/hd.c` come from it |
| [font8x8](https://github.com/dhepper/font8x8)<br>not in this repository | Daniel Hepper, after Marcel Sondaar and IBM | Public domain | The headings of the web page |

The AFL can't be combined with the GPL, so dvdtwo contains no GPL code. libdvdnav and libdvdread, which are GPL, are used only by
`tests/dvd_test.c`, in its own Docker image. Debian's dvdauthor, genisoimage and mjpegtools, FFmpeg and PCSX2 are used as tools to
build, test and take screenshots; no part of them is in this repository or in the program.

The screenshots are from [Tears of Steel](https://mango.blender.org), (CC) Blender Foundation, under
[CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).

## AI disclaimer

dvdtwo was made with an agentic workflow: AI agents worked on the code, directed by a seasoned software engineer.

Upscaling DVDs to 1080i on a graphics chip from 2000 that can't even hold a 1080 picture takes careful work: a filter built from blends,
drawn in strips just behind the TV's beam. Its CSS decryption was written in a clean room by a separate agent that never saw another
implementation. This would not have been possible without the help of AI in producing it.

This project is one of many proofs that AI can be used to create something useful, and not only slop.
