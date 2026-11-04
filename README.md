# CHBadApple

The **Bad Apple!!** shadow-art PV played on the [CHGame](https://github.com/bateske/CHGame) handheld:
128x96 black and white at 60 frames a second, streamed from the SD card, with a piezo version of the tune.

**The music is not included** and is not this
project's: *Bad Apple!!* is by Alstroemeria Records (arrangement, vocals by nomico) after ZUN's
Touhou theme; the shadow-art PV is by Anira. This repository holds only the player and the tools that
turn your own copy of the PV into the card file.

## What you need on the card

`BADAPPLE.DAT` (download it from the [v0.2 release](https://github.com/jadflat/CHBadApple/releases/tag/v0.2), or build it below) in the root of the CHGame's microSD card, and `BADAPPLE.CHG` in `GAMES\GAMES`.
Without the file the player says so (INSERT THE SD CARD ...) and keeps checking once a second.

## Building the card file yourself

```
yt-dlp -f "bv*[height<=480]+ba/b[height<=480]" -o out/src/badapple.%(ext)s <the PV's address>
python tools/make_dat.py out/src/badapple.webm out/card/BADAPPLE.DAT --fps 60
```

`make_dat.py` is deterministic: ffmpeg scales the 480x360 PV to 128x96 (area average) and, with
`--fps 60`, makes the in-between frames by motion interpolation (`minterpolate`); the script
thresholds at mid grey and writes one raw 1-bit frame per 1536 B (3 card blocks). `--fps 30` keeps the
PV's own frames (each is shown twice). See the header of the script for the format.

## Measured on the board (v0.1; v0.2 re-checked, 2026-11-05)

- Whole PV in real time (13,141 frames at 60 fps): every frame shown, none skipped; card read + unpack
  1.13 ms average, 1.27 ms worst; with the band flush a frame is ~7.7 ms of the 16.7 ms budget.
- Once, on the very first read after copying the file to the card, one read stalled 32.8 ms (one frame
  skipped, the clock kept time); it did not happen again.
- `BADAPPLE.DAT` (60 fps): 20,185,088 B. Player: 23,828 B flash, 13,088 B RAM.

## Controls

| Button | Action |
|---|---|
| A | Play (from the title) |
| START | Pause menu: resume, restart, title |
| START (hold 3 s) | Back to the CHGame menu |

## How it works

- A frame is one multi-block card read (`sd::stream`, 3 blocks) between `gfx_wait()` and the flush;
  each 512 B block is unpacked (a 256-entry table: 8 pixels -> 4 framebuffer bytes) while the next one
  arrives. No compression: the read costs the same every frame, so the worst frame is the average frame.
- Only the 128x96 band is sent to the panel (`gfx_flushRectAsync`, 12 bpp).
- The frame shown is the one `millis()` asks for since the start (minus pauses), so the video never
  drifts from the music; a late frame is skipped, not slowed down.
- Optional tune: `BadApple/tools/make_music.py` turns a note list you supply (`BadApple/tools/badapple_notes.txt`, not included) into `BadApple/Music.h`, a Playtune score (melody and bass). Without `Music.h` the player builds silent.

## Building

`./cl build` (flash and RAM), `./cl upload`, `./cl run BadApple/tools/scripts/smoke.txt out/smoke --card out/card/BADAPPLE.DAT`
(the simulator with the card file).

## Credits

- CHGame framework, board package and tools: Kevin Bates (bateske), Apache-2.0, vendored unchanged in
  `chgame/` (see `chgame/LICENSE` and `chgame/NOTICE`).
- The card streaming follows Kevin Bates's Ethan's Critters (`sd::stream` between the frame's wait and flush).
- Bad Apple!!: Alstroemeria Records feat. nomico, original by ZUN (Team Shanghai Alice); PV by Anira.
  Not included, not licensed here.
- The tune's notes: from the Bad Apple!! MIDI by PGFLIMSXD / nlexsctex / handhule90
  (github.com/Handhule90/badapple-midi, no licence: personal use only).
- Player code: MIT, jadflat (see LICENSE).
