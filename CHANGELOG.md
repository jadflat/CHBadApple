# Changelog

## 0.4 (2026-11-05)

- Four greys: `make_dat.py --gray` writes a version-2 DAT (2 bits a pixel, 6 blocks a frame, light 4x4 ordered
  dither); the player reads the format from the header and still plays version-1 (1-bit) DATs.
- Pause menu: MUSIC ON/OFF (kept until power-off). Turned back on, the tune restarts at the video's time.
- The clock and the tune start only after frame 0 is on the screen, so a slow first card read (the one-off
  33 ms stall seen after copying) no longer skips a frame.

## 0.3 (2026-11-05)

- Richer piezo tune: kick and clap from the MIDI's drum track as 12 ms cuts (falling chirp / high burst),
  bass (folded out of the piezo's weak low end) fills only real melody rests (>= 100 ms), all on one
  channel at 1 ms resolution with the same video timing as 0.2. Score 9,553 -> 19,694 B. Unheard on the PC:
  judged on the board.

## 0.2 (2026-11-05)

- Music now sounds on the board: audio::begin() needs an effects table to switch the piezo on (0.1 was silent).
  Board: 0 frames skipped in 60 s, card read max 1.27 ms.

## 0.1 (2026-11-05)

- First build: BADAPPLE.DAT streamed at 60 fps (motion-interpolated frames), 128x96 band, piezo tune
  (melody + bass) on the same clock, pause menu (resume / restart / title), no-card screen.
