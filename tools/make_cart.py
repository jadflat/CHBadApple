"""docs/cart.png: the 128x128 menu picture (an apple silhouette and the title), drawn here."""
from PIL import Image, ImageDraw

im = Image.new("RGB", (128, 128), (255, 255, 255))
d = ImageDraw.Draw(im)
d.rectangle([0, 0, 127, 15], fill=(0, 0, 0))
d.rectangle([0, 112, 127, 127], fill=(0, 0, 0))
d.ellipse([34, 34, 66, 76], fill=(0, 0, 0))          # the apple: two lobes and a dip
d.ellipse([58, 34, 94, 76], fill=(0, 0, 0))
d.ellipse([58, 28, 70, 40], fill=(255, 255, 255))
d.line([64, 38, 66, 24], fill=(0, 0, 0), width=3)    # stalk
d.polygon([(67, 28), (80, 20), (86, 24), (74, 31)], fill=(0, 0, 0))  # leaf
for y, t, c in ((90, "BAD APPLE!!", (0, 0, 0)), (114, "60 FPS", (255, 255, 255))):
    d.text((64 - d.textlength(t) // 2, y), t, fill=c)
im.save("docs/cart.png")
