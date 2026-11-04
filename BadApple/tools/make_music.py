"""Writes BadApple/Music.h: the Bad Apple!! score (BA_SCORE) for audio::music().

Reads the note list tools/badapple_notes.txt (voice, start tick, length,
MIDI note; 96 ticks a beat) and lays the whole tune out one millisecond at a
time on the piezo's single tone, then writes the changes as Playtune bytes.
Every time is computed in exact milliseconds of video time and rounded once,
so the rounding never accumulates.

v0.3 layout (one channel, so the player's LEAD/ARPEGGIO rules do not matter):
  - melody (voice 0): held over short rests, 12 ms gap between repeated pitches;
  - bass (voice 1): only where the melody really rests (>= REST_MS), folded up
    out of the piezo's weak low end;
  - drums: a kick (voice 2) is a 12 ms falling chirp, a clap (voice 3) a 12 ms
    burst of high random-ish pitches, a kick + clap a short chirp into the
    burst. They cut into whatever sounds (the 1-bit "beeper" way of drums).

Bytes: 0x90 n = note on (channel 0), 0x80 = note off, two bytes big-endian
(< 0x8000) = wait in ms, 0xF0 = stop.

    python BadApple/tools/make_music.py [--wav out.wav]
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parent / "Music.h"

# Measured against the PV audio (out/src/badapple.webm): tick 0 of the note
# list sounds at OFFSET_MS of video time, and a tick lasts MS_PER_TICK
# (138 BPM is 434.783/96 = 4.528990 ms; the PV runs a hair slower).
OFFSET_MS = 1302.0
MS_PER_TICK = 4.529620
BASS_SHIFT = 24          # bass up two octaves (piezo) ...
BASS_LOW = 55            # ... and anything still below G3 one more
GAP_MS = 12              # silence between repeated notes of one pitch
LEGATO_TICKS = 24        # a rest this short is held over
REST_MS = 100            # the bass fills melody rests at least this long
KICK = [(88, 3), (79, 3), (71, 3), (64, 3)]                  # (note, ms)
CLAP = [(100, 2), (96, 2), (103, 2), (98, 2), (104, 2), (97, 2)]       # 2.1-3.3 kHz
KICK_CLAP = [(88, 3), (76, 3), (103, 2), (97, 2), (101, 2), (96, 2)]
DRUMS = True


def load():
    voices = {0: [], 1: [], 2: [], 3: []}
    for line in (HERE / "badapple_notes.txt").read_text().splitlines():
        if line.strip() and not line.startswith("#"):
            v, s, n, p = map(int, line.split())
            if v == 1:
                p += BASS_SHIFT
                if p < BASS_LOW:
                    p += 12
            voices[v].append((s, n, p))
    for v in voices.values():
        v.sort()
    return voices


def ms(tick):
    return int(OFFSET_MS + tick * MS_PER_TICK + 0.5)


def lay(notes, line):
    """One voice into line[] (0 = silent): legato over short rests, a gap between repeats."""
    for k, (s, n, p) in enumerate(notes):
        on, off = ms(s), ms(s + n)
        nxt = notes[k + 1] if k + 1 < len(notes) else None
        if nxt and nxt[0] - (s + n) <= LEGATO_TICKS:
            off = ms(nxt[0])
            if nxt[2] == p:
                off -= GAP_MS
        for t in range(on, max(off, on + 1)):
            line[t] = p


def timeline(v):
    end = ms(max(s + n for vv in v.values() for s, n, _ in vv)) + 50
    mel, bass = [0] * end, [0] * end
    lay(v[0], mel)
    lay(v[1], bass)
    out = mel[:]
    t = 0
    while t < end:                              # real melody rests take the bass
        if mel[t]:
            t += 1
            continue
        u = t
        while u < end and not mel[u]:
            u += 1
        if u - t >= REST_MS:
            out[t:u] = bass[t:u]
        t = u
    if DRUMS:
        kicks = {s for s, _, _ in v[2]}
        claps = {s for s, _, _ in v[3]}
        for s in sorted(kicks | claps):
            pat = KICK_CLAP if s in kicks and s in claps else KICK if s in kicks else CLAP
            t = ms(s)
            for p, d in pat:
                out[t:t + d] = [p] * d
                t += d
    return out


def score(line):
    out, now, cur = [], 0, 0
    for t, p in enumerate(line):
        if p == cur:
            continue
        wait = t - now
        while wait > 0:
            w = min(wait, 0x7FFF)
            out += [w >> 8, w & 0xFF]
            wait -= w
        now, cur = t, p
        out += [0x90, p] if p else [0x80]
    out.append(0xF0)
    return out, now


def note_hz(n):                                 # Audio.cpp's noteHz()
    top = [4186, 4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902]
    sh = 9 - n // 12
    return top[n % 12] >> sh if sh >= 0 else 0


def wav(line, path, rate=22050):
    """The piezo pin as a WAV (square wave, 50% duty, pitch changes at a cycle's end)."""
    import wave
    data = bytearray()
    phase, hz = 0.0, 0
    per = rate // 1000
    for p in line:
        want = note_hz(p) if p else 0
        for _ in range(per):
            if want != hz and (hz == 0 or want == 0):   # start or stop at once
                hz, phase = want, 0.0
            if hz:
                data.append(200 if phase < 0.5 else 56)
                phase += hz / rate
                if phase >= 1.0:
                    phase -= 1.0
                    if want != hz:
                        hz = want
            else:
                data.append(128)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(rate)
        w.writeframes(bytes(data))


def main():
    line = timeline(load())
    data, end = score(line)
    body = ",".join(f"0x{b:02X}" for b in data)
    rows = [body[i:i + 100] for i in range(0, len(body), 100)]
    text = "\n".join([
        "// Generated by tools/make_music.py from tools/badapple_notes.txt: do not edit.",
        "// Bad Apple!! (Alstroemeria Records feat. nomico; original by ZUN). Notes from",
        "// the MIDI by PGFLIMSXD / nlexsctex / handhule90. Playtune score on one channel:",
        "// melody, bass in its rests, kick and clap; starts with the video (t = 0),",
        "// last change at %d ms." % end,
        "#pragma once",
        "#include <stdint.h>",
        "",
        "static const uint8_t BA_SCORE[%d] = {\n  %s\n};" % (len(data), "\n  ".join(rows)),
        ""])
    OUT.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {OUT.name}: {len(data)} B, ends {end} ms")
    if "--wav" in sys.argv:
        wav(line, sys.argv[sys.argv.index("--wav") + 1])


if __name__ == "__main__":
    main()
