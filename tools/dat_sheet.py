"""A contact sheet of BADAPPLE.DAT frames (1-bit v1 or 4-grey v2):
    python tools/dat_sheet.py DAT first count out.png [cols] [step]
--raw: python tools/dat_sheet.py DAT first count --raw > frames.gray  (8-bit grey frames for ffmpeg)"""
import struct, sys
from PIL import Image


def frames(dat, first, count, step=1):
    """Yield (w, h, bytes) 8-bit grey frames from a BADAPPLE.DAT."""
    with open(dat, "rb") as f:
        h = f.read(512)
        assert h[:8] == b"BADAPPLE", "not a BADAPPLE.DAT"
        ver, fps, n = struct.unpack_from("<HHI", h, 8)
        w, hh, bpf = struct.unpack_from("<HHH", h, 16)
        bpp = 2 if ver == 2 else 1
        for i in range(count):
            k = first + i * step
            if k >= n:
                return
            f.seek(512 * (1 + bpf * k))
            raw = f.read(w * hh * bpp // 8)
            if bpp == 1:
                px = Image.frombytes("1", (w, hh), raw).convert("L").tobytes()
            else:  # leftmost pixel in bits 7-6, 0 = black .. 3 = white
                px = bytes(((b >> s) & 3) * 85 for b in raw for s in (6, 4, 2, 0))
            yield w, hh, px


if __name__ == "__main__":
    dat, first, count = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    if sys.argv[4] == "--raw":
        for w, hh, px in frames(dat, first, count):
            sys.stdout.buffer.write(px)
        sys.exit()
    out = sys.argv[4]
    cols = int(sys.argv[5]) if len(sys.argv) > 5 else 6
    step = int(sys.argv[6]) if len(sys.argv) > 6 else 1
    fr = list(frames(dat, first, count, step))
    w, hh = fr[0][0], fr[0][1]
    rows = (len(fr) + cols - 1) // cols
    sheet = Image.new("L", (cols * (w + 2), rows * (hh + 2)), 128)
    for i, (_, _, px) in enumerate(fr):
        sheet.paste(Image.frombytes("L", (w, hh), px), ((i % cols) * (w + 2), (i // cols) * (hh + 2)))
    sheet.save(out)
    print(len(fr), "frames", w, hh)
