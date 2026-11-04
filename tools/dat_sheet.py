"""A contact sheet of BADAPPLE.DAT frames: python tools/dat_sheet.py DAT first count out.png [cols]"""
import struct, sys
from PIL import Image

dat, first, count, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
cols = int(sys.argv[5]) if len(sys.argv) > 5 else 6
with open(dat, "rb") as f:
    h = f.read(512)
    fps, n = struct.unpack_from("<HI", h, 10)
    w, hh, bpf = struct.unpack_from("<HHH", h, 16)
    rows = (count + cols - 1) // cols
    sheet = Image.new("L", (cols * (w + 2), rows * (hh + 2)), 128)
    for i in range(count):
        f.seek(512 * (1 + bpf * (first + i)))
        im = Image.frombytes("1", (w, hh), f.read(w * hh // 8))
        sheet.paste(im.convert("L"), ((i % cols) * (w + 2), (i // cols) * (hh + 2)))
sheet.save(out)
print(fps, n, w, hh)
