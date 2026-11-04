"""Builds BADAPPLE.DAT (the frames on the SD card) from the downloaded PV. Deterministic.

    python tools/make_dat.py out/src/badapple.webm out/card/BADAPPLE.DAT [--fps 30|60] [--frames N] [--png DIR]

Block 0 (512 B, little-endian):
    0  "BADAPPLE"        magic
    8  u16 version (1)
   10  u16 fps           source frames a second (30, or 60 when interpolated)
   12  u32 frames
   16  u16 width, u16 height (128 x 96)
   20  u16 blocks a frame (3)
   22  u32 crc32 of every frame byte (for the PC side only)
From block 1: each frame 1536 B (3 blocks), 1 bit a pixel, rows top to bottom, MSB = leftmost pixel,
1 = white. Raw: a frame read is one CMD18 of 3 blocks (~1.5 ms on the board), constant cost, no decode.

ffmpeg does the scaling (area average of the 480x360 PV to 128x96) and, with --fps 60, the motion
interpolation (minterpolate); this script thresholds at mid grey.
"""
import argparse, os, struct, subprocess, sys, zlib

W, H = 128, 96
FB = W * H // 8          # 1536
BPF = FB // 512


def frames(src, fps, limit):
    vf = "scale=%d:%d:flags=area,format=gray" % (W, H)
    if fps == 60:
        vf = "minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:me_mode=bidir:vsbmc=1," + vf
    cmd = ["ffmpeg", "-v", "error", "-threads", "1", "-i", src, "-an", "-vf", vf, "-f", "rawvideo", "-pix_fmt", "gray", "-"]
    if limit:
        cmd[cmd.index("-an"):cmd.index("-an")] = ["-frames:v", str(limit)]
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE)
    while True:
        b = p.stdout.read(W * H)
        if len(b) < W * H:
            break
        yield b
    p.wait()


def pack(g):
    out = bytearray(FB)
    for i in range(0, W * H, 8):
        v = 0
        for k in range(8):
            v = (v << 1) | (g[i + k] >= 128)
        out[i >> 3] = v
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dat")
    ap.add_argument("--fps", type=int, default=30, choices=(30, 60))
    ap.add_argument("--frames", type=int, default=0, help="only the first N (tests)")
    ap.add_argument("--png", help="also write every 30th frame as PNG here")
    a = ap.parse_args()
    try:
        import numpy as np
    except ImportError:
        np = None
    body = bytearray()
    n = 0
    for g in frames(a.src, a.fps, a.frames):
        if np is not None:
            px = np.frombuffer(g, np.uint8) >= 128
            body += np.packbits(px).tobytes()
        else:
            body += pack(g)
        if a.png and n % 30 == 0:
            from PIL import Image
            os.makedirs(a.png, exist_ok=True)
            Image.frombytes("L", (W, H), bytes(255 if c >= 128 else 0 for c in g)).save(os.path.join(a.png, "f%05d.png" % n))
        n += 1
    hdr = b"BADAPPLE" + struct.pack("<HHIHHHI", 1, a.fps, n, W, H, BPF, zlib.crc32(body))
    os.makedirs(os.path.dirname(os.path.abspath(a.dat)), exist_ok=True)
    with open(a.dat, "wb") as f:
        f.write(hdr.ljust(512, b"\0"))
        f.write(body)
    print("%s: %d frames at %d fps, %d bytes, crc %08x" % (a.dat, n, a.fps, 512 + len(body), zlib.crc32(body)))


if __name__ == "__main__":
    sys.exit(main())
