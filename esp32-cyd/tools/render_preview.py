#!/usr/bin/env python3
"""Turn PC-build draw traces into rough PNG previews (fonts are approximations of the TFT_eSPI ones).
Usage: render_preview.py TRACE_DIR OUT_PNG [scenario ...]"""
import sys, os, glob
from PIL import Image, ImageDraw, ImageFont
here = os.path.dirname(os.path.abspath(__file__))
SC = 2
def col(v): v = int(v); return (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
FS = {1: 9, 2: 14, 4: 22}
fonts = {k: ImageFont.load_default(size=v * SC) for k, v in FS.items()}
FH = {1: 8, 2: 16, 4: 26}
def render(path):
    im = Image.new("RGB", (320 * SC, 240 * SC), (0, 0, 0)); d = ImageDraw.Draw(im)
    logo = Image.open(os.path.join(here, "..", "..", "static", "cap-logo.png")).convert("RGBA")
    P = lambda *v: [int(x) * SC for x in v]
    for line in open(path):
        t = line.rstrip("\n").split("\t")
        o = t[0]
        if o == "fillScreen": d.rectangle([0, 0, 320 * SC, 240 * SC], fill=col(t[1]))
        elif o == "fillRect": x, y, w, h = map(int, t[1:5]); d.rectangle([x * SC, y * SC, (x + w) * SC - 1, (y + h) * SC - 1], fill=col(t[5]))
        elif o == "fillRoundRect": x, y, w, h, r = map(int, t[1:6]); d.rounded_rectangle([x * SC, y * SC, (x + w) * SC - 1, (y + h) * SC - 1], r * SC, fill=col(t[6]))
        elif o == "hline": x, y, w = map(int, t[1:4]); d.line([x * SC, y * SC, (x + w) * SC, y * SC], fill=col(t[4]), width=SC)
        elif o == "line": d.line(P(*t[1:5]), fill=col(t[5]), width=SC)
        elif o == "fillCircle": x, y, r = map(int, t[1:4]); d.ellipse([(x - r) * SC, (y - r) * SC, (x + r) * SC, (y + r) * SC], fill=col(t[4]))
        elif o == "circle": x, y, r = map(int, t[1:4]); d.ellipse([(x - r) * SC, (y - r) * SC, (x + r) * SC, (y + r) * SC], outline=col(t[4]), width=SC)
        elif o == "tri": d.polygon(P(*t[1:7]), fill=col(t[7]))
        elif o == "image":
            x, y, w, h = map(int, t[1:5]); l = logo.resize((w * SC, h * SC)); bg = Image.new("RGBA", l.size, (255, 255, 255, 255)); bg.alpha_composite(l); im.paste(bg.convert("RGB"), (x * SC, y * SC))
        elif o == "text":
            x, y, font, datum, fg, bgc, pad, size = map(int, t[1:9]); s = "\t".join(t[9:])
            f = fonts[font] if not (font == 4 and size == 2) else ImageFont.load_default(size=FS[4] * 2 * SC)
            h = FH[font] * (size if font == 4 else 1) * SC
            w = d.textlength(s, font=f)
            if datum == 1: x0 = x * SC - w / 2
            elif datum in (2, 8): x0 = x * SC - w
            elif datum == 4: x0 = x * SC - w / 2
            else: x0 = x * SC
            y0 = y * SC - (h if datum == 8 else (h / 2 if datum == 4 else 0))
            if pad:
                pw = pad * SC; px0 = x0 if datum == 0 else (x0 + w - pw if datum in (2, 8) else x0 + w / 2 - pw / 2)
                d.rectangle([px0, y0, px0 + pw, y0 + h], fill=col(bgc))
            d.text((x0, y0), s, font=f, fill=col(fg))
    return im
if __name__ == "__main__":
    tdir, out = sys.argv[1], sys.argv[2]; names = sys.argv[3:] or ["normal"]
    files = [f for n in names for f in sorted(glob.glob(os.path.join(tdir, "trace_%s_*.txt" % n)))]
    ims = [render(f) for f in files]
    cols = 2; rows = (len(ims) + 1) // 2; W, H = ims[0].size
    sheet = Image.new("RGB", (cols * W + (cols + 1) * 10, rows * H + (rows + 1) * 10), (60, 60, 60))
    for i, im in enumerate(ims): sheet.paste(im, (10 + (i % cols) * (W + 10), 10 + (i // cols) * (H + 10)))
    sheet.save(out); print(out, sheet.size, len(ims), "screens")
