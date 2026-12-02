# CHBadApple

The **Bad Apple!!** shadow-art PV played on the [CHGame](https://github.com/bateske/CHGame) handheld:
128x96 in four greys (or black and white) at 60 frames a second, streamed from the SD card, with a piezo version of the tune.

![Bad Apple!! on CHGame (rendered from the grey BADAPPLE.DAT)](docs/badapple.gif)

*The clip and stills are rendered from the frames in the grey `BADAPPLE.DAT` (scaled 3x), not filmed on
the board. The title and pause-menu shots are from the CHGame simulator.*

| Title | Pause menu |
|---|---|
| ![title](docs/title.png) | ![pause menu](docs/menu.png) |

![still](docs/still1.png) ![still](docs/still2.png) ![still](docs/still3.png)

![Contact sheet: every 9 s of the PV](docs/sheet.png)

**Included, but not this project's and not licensed by it:** the piezo tune (`BadApple/Music.h`, a
transcription of the Bad Apple!! MIDI by PGFLIMSXD / nlexsctex / handhule90; the song is by Alstroemeria
Records feat. nomico, after ZUN's Touhou theme) and, in the release, `BADAPPLE.DAT` (a rendering of the
shadow-art PV by Anira).

## What you need on the card

Supports CHGame Rev0 and Rev1/1.5 (CHGame 0.4.1). Rev1 is untested on real hardware. `BADAPPLE.chgame` is one file with a build for each board; `BADAPPLE-0.6.0-rev0.CHG` and `BADAPPLE-0.6.0-rev1.CHG` are the per-board files for the SD card.

`BADAPPLE.DAT` in the root of the CHGame's microSD card, and the `.CHG` for your board in `GAMES\GAMES`, both from the
[v0.6.0 release](https://github.com/jadflat/CHBadApple/releases/tag/v0.6.0). Two DATs are there:

- `BADAPPLE.DAT` (40.4 MB): four greys, light ordered dither (header version 2). The one to use.
- `BADAPPL1.DAT` (20.2 MB): black and white (version 1), half the size. Put it in the card's root too:
  on the title, LEFT / RIGHT pick between the DATs on the card (`BADAPPLE.DAT`,
  `BADAPPL1.DAT`); the title names the file and shows 4G (four grey) or 1B (1-bit).

The player reads the format from the file's header and plays either.
Without the file the player says so (INSERT THE SD CARD ...) and keeps checking once a second.

## Building the card file yourself

```
yt-dlp -f "bv*[height<=480]+ba/b[height<=480]" -o out/src/badapple.%(ext)s <the PV's address>
python tools/make_dat.py out/src/badapple.webm out/gray60/BADAPPLE.DAT --fps 60 --gray
```

`make_dat.py` is deterministic: ffmpeg scales the 480x360 PV to 128x96 (area average) and, with
`--fps 60`, makes the in-between frames by motion interpolation (`minterpolate`); the script
quantises to 4 greys with a light 4x4 ordered dither (`--gray`, 2 bits a pixel, 3072 B = 6 card blocks a
frame) or, without `--gray`, thresholds at mid grey (1 bit, 1536 B = 3 blocks). The player reads which from the
file's header and plays either. `--fps 30` keeps the
PV's own frames (each is shown twice). See the header of the script for the format.

## Measured on the board (v0.4 timing, four greys, 2026-11-05; 0.5 only added the picker)

- Whole PV (13,141 frames at 60 fps, 40,369,664 B DAT): none skipped; 6-block read + unpack 1.92 ms average,
  2.04 ms worst; worst video frame 8.5 ms of the 16.7 ms budget. Player 0.5: 34,808 B flash, 13,112 B RAM.

## Measured on the board (v0.1; v0.2 re-checked, 2026-11-05)

- Whole PV in real time (13,141 frames at 60 fps): every frame shown, none skipped; card read + unpack
  1.13 ms average, 1.27 ms worst; with the band flush a frame is ~7.7 ms of the 16.7 ms budget.
- Once, on the very first read after copying the file to the card, one read stalled 32.8 ms (one frame
  skipped, the clock kept time); it did not happen again.
- `BADAPPLE.DAT` (60 fps): 20,185,088 B. Player: 23,828 B flash, 13,088 B RAM (v0.3 with the bigger tune: 33,678 B flash, same RAM).

## Controls

| Button | Action |
|---|---|
| A | Play (from the title) |
| START | Pause menu: resume, restart, title, music on/off |
| START (hold 3 s) | Back to the CHGame menu |

## How it works

- A frame is one multi-block card read (`sd::stream`, 6 blocks, or 3 for a 1-bit file) between `gfx_wait()` and the flush;
  each 512 B block is unpacked (a 256-entry table: 8 pixels -> 4 framebuffer bytes) while the next one
  arrives. No compression: the read costs the same every frame, so the worst frame is the average frame.
- Only the 128x96 band is sent to the panel (`gfx_flushRectAsync`, 12 bpp).
- The frame shown is the one `millis()` asks for since the start (minus pauses), so the video never
  drifts from the music; a late frame is skipped, not slowed down. The clock starts only once frame 0 is on
  the screen, so a slow first read (the card's housekeeping after a copy) delays the start, not the video.
- MUSIC OFF in the pause menu lets the video run on silently; turned back on, the tune restarts at its first
  note at or after the video's time.
- The tune (`BadApple/Music.h`, from `BadApple/tools/make_music.py`) is a Playtune score laid out one
  millisecond at a time on the piezo's one tone: the melody, the bass in its rests, and the drums as short
  cuts (a kick is a 12 ms falling chirp, a clap a 12 ms burst of high pitches), on the same video clock.

## Building

`./cl build` (flash and RAM), `./cl upload`, `./cl run BadApple/tools/scripts/smoke.txt out/smoke --card out/card/BADAPPLE.DAT`
(the simulator with the card file).

## Credits

- CHGame framework, board package and tools: Kevin Bates (bateske), Apache-2.0, vendored unchanged in
  `chgame/` (see `chgame/LICENSE` and `chgame/NOTICE`).
- The card streaming follows Kevin Bates's Ethan's Critters (`sd::stream` between the frame's wait and flush).
- Bad Apple!!: Alstroemeria Records feat. nomico, original by ZUN (Team Shanghai Alice); PV by Anira.
  The PV rendering (release DAT) and the tune are not licensed here.
- The tune's notes: from the Bad Apple!! MIDI by PGFLIMSXD / nlexsctex / handhule90
  (github.com/Handhule90/badapple-midi, no licence), transcribed for the piezo in `BadApple/Music.h`
  (source note list `BadApple/tools/badapple_notes.txt`).
- Player code: MIT, jadflat (see LICENSE).
