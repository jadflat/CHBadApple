"""Builds BADAPPLE.DAT (the frames on the SD card) from the downloaded PV. Deterministic.

    python tools/make_dat.py out/src/badapple.webm out/card/BADAPPLE.DAT [--fps 30|60] [--gray [--dither S]]
                             [--frames N] [--png DIR]

Block 0 (512 B, little-endian):
    0  "BADAPPLE"        magic
    8  u16 version (1: 1 bit a pixel; 2: --gray, 2 bits a pixel)
   10  u16 fps           source frames a second (30, or 60 when interpolated)
   12  u32 frames
   16  u16 width, u16 height (128 x 96)
   20  u16 blocks a frame (3; 6 for --gray)
   22  u32 crc32 of every frame byte (for the PC side only)
   26  u16 bits a pixel (1 or 2)
From block 1: each frame 1536 B (3 blocks), 1 bit a pixel, rows top to bottom, MSB = leftmost pixel,
1 = white. Raw: a frame read is one CMD18 of 3 blocks (~1.5 ms on the board), constant cost, no decode.
--gray: each frame 3072 B (6 blocks), 2 bits a pixel, leftmost pixel in bits 7-6, 0 = black .. 3 = white
(levels 0, 85, 170, 255), quantised with a light 4x4 ordered dither (--dither, 0 = plain rounding).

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


BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


def quant(np, g, strength):
    """Grey bytes -> levels 0..3: round to the nearest of 0/85/170/255, the rounding point moved by a 4x4
    ordered-dither offset of +-strength/2 of a step."""
    g = np.frombuffer(g, np.uint8).reshape(H, W).astype(np.int32)
    t = (np.array(BAYER, np.int32) * 2 + 1 - 16)            # -15..15, in 32nds of a step
    t = np.tile(t, (H // 4, W // 4))
    v = g * 32 + np.round(t * 85 * strength).astype(np.int32)
    return np.clip((v + 85 * 16) // (85 * 32), 0, 3).astype(np.uint8)


def pack2(np, q):
    q = q.reshape(-1, 4)
    return (q[:, 0] << 6 | q[:, 1] << 4 | q[:, 2] << 2 | q[:, 3]).astype(np.uint8).tobytes()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dat")
    ap.add_argument("--fps", type=int, default=30, choices=(30, 60))
    ap.add_argument("--gray", action="store_true", help="2 bits a pixel (4 greys), 6 blocks a frame")
    ap.add_argument("--dither", type=float, default=0.5, help="--gray: ordered-dither strength 0..1")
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
        if a.gray:
            q = quant(np, g, a.dither)
            body += pack2(np, q)
        elif np is not None:
            px = np.frombuffer(g, np.uint8) >= 128
            body += np.packbits(px).tobytes()
        else:
            body += pack(g)
        if a.png and n % 30 == 0:
            from PIL import Image
            os.makedirs(a.png, exist_ok=True)
            pix = (q * 85).astype(np.uint8).tobytes() if a.gray else bytes(255 if c >= 128 else 0 for c in g)
            Image.frombytes("L", (W, H), pix).save(os.path.join(a.png, "f%05d.png" % n))
        n += 1
    bpp = 2 if a.gray else 1
    hdr = b"BADAPPLE" + struct.pack("<HHIHHHIH", bpp, a.fps, n, W, H, BPF * bpp, zlib.crc32(body), bpp)
    os.makedirs(os.path.dirname(os.path.abspath(a.dat)), exist_ok=True)
    with open(a.dat, "wb") as f:
        f.write(hdr.ljust(512, b"\0"))
        f.write(body)
    print("%s: %d frames at %d fps, %d bytes, crc %08x" % (a.dat, n, a.fps, 512 + len(body), zlib.crc32(body)))


if __name__ == "__main__":
    sys.exit(main())
