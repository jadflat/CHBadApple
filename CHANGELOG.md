# Changelog

## 0.6.0 (2026-12-02)

- Supports CHGame Rev0 and Rev1/1.5 (CHGame 0.4.1). Rev1 is untested on real hardware.
- `BADAPPLE.chgame` is one file with a build for each board; `BADAPPLE-0.6.0-rev0.CHG` and `-rev1.CHG` are the per-board files for the SD card. The DATs are unchanged.
- Vendored CHGame updated to 0.4.1.

## 0.5.1 (2026-11-09)

- The picker lists only the two videos that exist, `BADAPPLE.DAT` (four grey) and `BADAPPL1.DAT` (1-bit). The CHGame
  Player app asked for `BADAPPL2.DAT` and `BADAPPL3.DAT` before starting, because 0.5 named them.

## 0.5 (2026-11-05)

- Pick the video on the title: LEFT / RIGHT cycle through the good DATs in the card's root (`BADAPPLE.DAT`,
  `BADAPPL1.DAT`, `BADAPPL2.DAT`, `BADAPPL3.DAT`); the title names the file and shows 4G (four grey) or 1B (1-bit).
  With one DAT on the card nothing changes. Tried on the board with two DATs: switches, 0 frames skipped. The 1-bit file is `BADAPPL1.DAT` on the card.
- Fix: the title's lower lines (and THE END at the top) stayed on the panel behind the video, because only the band
  is flushed; the first video frame (and a resume) now goes out whole.
- Fix: framebuffer cleared only after the previous flush finished (simulator BUG line).

## 0.4.1 (2026-11-05)

- Docs and licence tidy only (no code change).

## 0.4 (2026-11-05)

- Four greys: `make_dat.py --gray` writes a version-2 DAT (2 bits a pixel, 6 blocks a frame, light 4x4 ordered
  dither); the player reads the format from the header and still plays version-1 (1-bit) DATs.
- Pause menu: MUSIC ON/OFF (kept until power-off). Turned back on, the tune restarts at the video's time.
- The clock and the tune start only after frame 0 is on the screen, so a slow first card read (the one-off
  33 ms stall seen after copying) no longer skips a frame.
- The tune is included in the source; the release also ships the 1-bit DAT as `BADAPPLE-1bit.DAT`.

## 0.3 (2026-11-05)

- Richer piezo tune: kick and clap from the MIDI's drum track as 12 ms cuts (falling chirp / high burst),
  bass (folded out of the piezo's weak low end) fills only real melody rests (>= 100 ms), all on one
  channel at 1 ms resolution with the same video timing as 0.2. Score 9,553 -> 19,694 B. Heard on the board and judged good by the user.

## 0.2 (2026-11-05)

- Piezo switched on: audio::begin() needs an effects table (0.1 was silent). Heard on the board and judged good by the user.
  Board: 0 frames skipped in 60 s, card read max 1.27 ms.

## 0.1 (2026-11-05)

- First build: BADAPPLE.DAT streamed at 60 fps (motion-interpolated frames), 128x96 band, piezo tune
  (melody + bass) on the same clock, pause menu (resume / restart / title), no-card screen.
