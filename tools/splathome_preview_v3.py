# SplatHome-NX v3 (build 4) layout preview -- SIMULATION rendered with PIL (not a console capture).
# Mirrors the v2 coordinates in projects/splathome/src/SplatHomeView.cpp (1280x720 logical).
import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W, H = 1280, 720
FD = "/workspace/work/splathome/repo/projects/cards/romfs/fonts/"
def font(w, s): return ImageFont.truetype(FD + f"Inter-{w}.ttf", s)
F_BIG, F_SUB, F_SM, F_XS = font(700, 31), font(500, 20), font(500, 16), font(500, 13)
def hexc(h): return tuple(int(h[i:i+2], 16) for i in (1, 3, 5))
def mix(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
def pastel(c): return mix(c, (255, 255, 255), 0.45)
JL, JR = hexc("#5A2BD8"), hexc("#A6E81E")   # Splatoon 3 OLED-like Joy-Con (purple / green)
A, B = pastel(JL), pastel(JR); MID = mix(mix(A, B, .5), (255, 199, 230), .18)
img = Image.new("RGB", (W, H)); px = img.load()
for y in range(H):
    for x in range(W):
        t = min(1, max(0, x / W * .68 + y / H * .32))
        px[x, y] = mix(A, MID, t * 2) if t < .5 else mix(MID, B, (t - .5) * 2)
img = img.convert("RGBA")
def ov(): return Image.new("RGBA", (W, H), (0, 0, 0, 0))
def blend(L):
    global img; img = Image.alpha_composite(img, L)
L = ov(); d = ImageDraw.Draw(L)
for (cx, cy, r, a) in [(300, 180, 260, 15), (980, 520, 300, 13), (760, 120, 180, 13)]:
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 255, 255, a))
blend(L.filter(ImageFilter.GaussianBlur(40)))
BG = img.copy()
BG = img.copy()
def shadow(x, y, w, h, rad, a=1.0, spread=18, oy=12):
    L = ov(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x, y + oy, x + w, y + h + oy], rad, fill=(26, 8, 43, int(110 * a)))
    blend(L.filter(ImageFilter.GaussianBlur(spread * 0.55)))
def glass(x, y, w, h, rad, tint=(255, 255, 255), a=1.0, s=1.0):
    # blurred backdrop copy (like captureToOffscreen + applyBlur), tint, milk, sheen, rims, speculars
    global img
    x0, y0 = int(max(0, x)), int(max(0, y)); x1, y1 = int(min(W, x + w)), int(min(H, y + h))
    m = Image.new("L", (W, H), 0); ImageDraw.Draw(m).rounded_rectangle([x, y, x + w, y + h], rad, fill=int(255 * a))
    blur = BG.filter(ImageFilter.GaussianBlur(10)); img = Image.composite(blur, img, m)
    L = ov(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x, y, x + w, y + h], rad, fill=tint + (int(36 * s * a),))
    d.rounded_rectangle([x, y, x + w, y + h], rad, fill=(255, 255, 255, int(26 * s * a)))
    d.rounded_rectangle([x + 1.5, y + 1.5, x + w - 1.5, y + 1.5 + min(h * .48, 120)], max(2, rad - 1.5), fill=(255, 255, 255, int(14 * s * a)))
    blend(L)
    G = ov(); gd = ImageDraw.Draw(G); gh = int(min(h * .30, 56))
    for k in range(gh): gd.line([x + rad * .55, y + 2 + k, x + w - rad * .55, y + 2 + k], fill=(255, 255, 255, int(33 * s * a * (1 - k / gh))))
    blend(G)
    L = ov(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x + 2.5, y + 2.5, x + w - 2.5, y + h - 2.5], max(2, rad - 2.5), outline=(255, 255, 255, int(41 * a)), width=1)
    d.rounded_rectangle([x, y, x + w, y + h], rad, outline=(255, 255, 255, int(122 * a)), width=1)
    d.arc([x, y, x + 2 * rad, y + 2 * rad], 180, 270, fill=(255, 255, 255, int(216 * a)), width=2)
    d.line([x + rad, y + .8, x + rad + w * .30, y + .8], fill=(255, 255, 255, int(178 * a)), width=2)
    d.line([x + .8, y + rad, x + .8, y + rad + h * .22], fill=(255, 255, 255, int(115 * a)), width=1)
    d.arc([x + w - 2 * rad, y + h - 2 * rad, x + w, y + h], 0, 90, fill=(255, 255, 255, int(102 * a)), width=1)
    blend(L)
def frost(x, y, w, h, rad, s=1.0):
    shadow(x, y, w, h, rad, .5, 14, 8); glass(x, y, w, h, rad, (255, 230, 245), 1.0, s)
ART = "/workspace/work/splathome/art/"
_c = {}
def tex(k):
    if k not in _c: _c[k] = Image.open(ART + k + ".jpg").convert("RGBA").resize((256, 256), Image.LANCZOS)
    return _c[k]
def art(k, w, h, rad, tint=None):
    t = tex(k); a = w / h
    if a < 1: sw = 256 * a; box = ((256 - sw) / 2, 0, (256 + sw) / 2, 256)
    else: sh = 256 / a; box = (0, (256 - sh) / 2, 256, (256 + sh) / 2)
    t = t.crop(tuple(int(v) for v in box)).resize((int(w), int(h)), Image.LANCZOS)
    if tint: t = Image.blend(t, Image.new("RGBA", t.size, (20, 8, 30, 255)), tint)
    m = Image.new("L", t.size, 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, t.size[0] - 1, t.size[1] - 1], rad, fill=255); t.putalpha(m); return t
def paste(t, x, y):
    L = ov(); L.paste(t, (int(x), int(y)), t); blend(L)
def text(xy, s, f, fill=(255, 255, 255, 255), sh=True):
    L = ov(); d = ImageDraw.Draw(L)
    if sh: d.text((xy[0] + 1, xy[1] + 1.5), s, font=f, fill=(31, 13, 51, 56))
    d.text(xy, s, font=f, fill=fill); blend(L)
WH = (255, 255, 255, 242)
# ---- sidebar flush to the left edge
frost(-44, 104, 124, 516, 46, .9)
for i, k in enumerate(["user", "news", "shop", "sphaira", "ctrl", "gear", "power"]):
    cx, cy = 40, 150 + i * 71
    L = ov(); d = ImageDraw.Draw(L)
    foc = (k == "sphaira"); r = 25 if foc else 22
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 255, 255, 235 if foc else 77), outline=(255, 255, 255, 255 if foc else 140), width=2 if foc else 1)
    g = (97, 56, 133, 255) if foc else WH
    if k == "user":
        d.ellipse([cx - 5.5, cy - 10.5, cx + 5.5, cy + .5], fill=g); d.rounded_rectangle([cx - 9, cy + 2, cx + 9, cy + 11], 4, fill=g)
        d.ellipse([cx + 10, cy - 22, cx + 22, cy - 10], fill=(255, 255, 255, 255)); d.ellipse([cx + 11.5, cy - 20.5, cx + 20.5, cy - 11.5], fill=(51, 217, 115, 255))
    elif k == "news":
        d.rounded_rectangle([cx - 11, cy - 9, cx + 11, cy + 9], 3, outline=g, width=2); d.line([cx - 7, cy - 3, cx + 7, cy - 3], fill=g, width=2); d.line([cx - 7, cy + 2, cx + 7, cy + 2], fill=g, width=2)
    elif k == "shop":
        d.rounded_rectangle([cx - 10, cy - 5, cx + 10, cy + 11], 3, outline=g, width=2); d.arc([cx - 5, cy - 11, cx + 5, cy + 1], 180, 360, fill=g, width=2)
    elif k == "sphaira":
        d.ellipse([cx - 11, cy - 11, cx + 11, cy + 11], outline=g, width=2); d.pieslice([cx - 9, cy - 7, cx + 9, cy + 9], 0, 180, fill=g)
    elif k == "ctrl":
        d.rounded_rectangle([cx - 11, cy - 10, cx - 2, cy + 10], 4, outline=g, width=2); d.rounded_rectangle([cx + 2, cy - 10, cx + 11, cy + 10], 4, outline=g, width=2)
    elif k == "gear":
        for a in range(8):
            an = a * math.pi / 4; d.line([cx + math.cos(an) * 6, cy + math.sin(an) * 6, cx + math.cos(an) * 11, cy + math.sin(an) * 11], fill=g, width=3)
        d.ellipse([cx - 8, cy - 8, cx + 8, cy + 8], fill=g); d.ellipse([cx - 3.5, cy - 3.5, cx + 3.5, cy + 3.5], fill=(200, 170, 210, 255))
    else:
        d.arc([cx - 9, cy - 9, cx + 9, cy + 9], -60, 240, fill=g, width=2); d.line([cx, cy - 12, cx, cy - 2], fill=g, width=2)
    blend(L)

def bgat(x, y):
    t = min(1, max(0, x / W * .68 + y / H * .32)); return mix(A, MID, t * 2) if t < .5 else mix(MID, B, (t - .5) * 2)
# ---- status: minimal Switch icon, clock, wifi, battery
L = ov(); d = ImageDraw.Draw(L)
clk = "3:10"; cw = d.textlength(clk, font=F_SUB); clockX = 1134 - cw
x0, cy = clockX - 58, 40; h = 19; y0 = cy - h / 2; jw = 8.5; w = 40
d.rectangle([x0 + jw, y0, x0 + w - jw, y0 + h], outline=WH, width=2)
d.rectangle([x0 + jw + 3.2, y0 + 3.2, x0 + w - jw - 3.2, y0 + h - 3.2], outline=WH, width=1)
d.rounded_rectangle([x0, y0, x0 + jw + 6, y0 + h], 6, outline=WH, width=2); d.rectangle([x0 + jw + 1, y0 + 2, x0 + jw + 6, y0 + h - 2], fill=(0, 0, 0, 0))
d.rounded_rectangle([x0 + w - jw - 6, y0, x0 + w, y0 + h], 6, outline=WH, width=2); d.rectangle([x0 + w - jw - 6, y0 + 2, x0 + w - jw - 1, y0 + h - 2], fill=(0, 0, 0, 0))
for (cxd, f1, f2) in [(x0 + jw / 2, .30, .70), (x0 + w - jw / 2, .70, .30)]:
    d.ellipse([cxd - 1.4, y0 + h * f1 - 1.4, cxd + 1.4, y0 + h * f1 + 1.4], fill=WH); d.ellipse([cxd - 1, y0 + h * f2 - 1, cxd + 1, y0 + h * f2 + 1], fill=WH)
cxw, by = 1158, 48
d.ellipse([cxw - 2.3, by - 3.8, cxw + 2.3, by + .8], fill=WH)
for i in range(3):
    r = 6 + i * 4.6; d.arc([cxw - r, by - 1.5 - r, cxw + r, by - 1.5 + r], 225, 315, fill=WH, width=2)
d.rounded_rectangle([1184, 31.5, 1220, 48.5], 4, outline=WH, width=2); d.rectangle([1221, 36, 1224, 44], fill=WH); d.rounded_rectangle([1187, 34.5, 1187 + 30 * .8, 45.5], 2, fill=WH)
blend(L)
text((clockX, 28), clk, F_SUB); text((1229, 32), "80%", F_XS)
# ---- row header + row
L = ov(); d = ImageDraw.Draw(L); gx, gy = 374, 62
for i in range(4): d.rounded_rectangle([gx + (i % 2) * 12, gy + (i // 2) * 12, gx + (i % 2) * 12 + 10, gy + (i // 2) * 12 + 10], 2, fill=WH)
sx = gx + 40; d.polygon([(sx, gy + 8), (sx + 8, gy + 8), (sx + 4, gy + 2)], fill=WH); d.polygon([(sx, gy + 14), (sx + 8, gy + 14), (sx + 4, gy + 20)], fill=WH); blend(L)
text((sx + 14, gy), "Recent", F_SUB)
row = ["zelda", "stardew", "silksong", "odyssey", "hades"]
for i, k in enumerate(row):
    x = 372 + i * (172 + 18)
    if x > 1262: break
    shadow(x, 112, 172, 172, 28, .35, 8, 6)
    paste(art(k, 172, 172, 28), x, 112)
# ---- game panel
frost(120, 314, 676, 362, 30, 1.0)
text((150, 344), "Splatoon 2", F_BIG)
# minimal cartridge icon
cxg = 796 - 56 + (30 - 36 * .74) / 2; cyg = 338; cwg = 36 * .74; chg = 36
L = ov(); d = ImageDraw.Draw(L); d.rounded_rectangle([cxg, cyg, cxg + cwg, cyg + chg], cwg * .2, fill=(255, 255, 255, 245))
nc = mix(bgat(cxg, cyg + 28), (140, 64, 102), .45); tw = cwg * .36; ty = cyg + chg * .70
d.polygon([(cxg + cwg / 2 - tw / 2, ty), (cxg + cwg / 2 + tw / 2, ty), (cxg + cwg / 2, ty + chg * .13)], fill=nc + (217,)); blend(L)
tabs = ["Achievements", "News", "Inf"]
for i, tname in enumerate(tabs):
    y = 404 + i * 34
    if i == 2:
        L = ov(); d = ImageDraw.Draw(L); tw = d.textlength(tname, font=font(500, 16)); d.rounded_rectangle([140, y - 3, 140 + tw + 22, y + 22], 12, fill=(255, 255, 255, 242)); blend(L)
        text((151, y + 1), tname, font(500, 16), fill=(140, 77, 140, 255), sh=False)
    else: text((150, y), tname, font(500, 16), fill=(255, 255, 255, 217))
L = ov(); d = ImageDraw.Draw(L); d.rectangle([146, 512, 376, 513], fill=(255, 255, 255, 153)); d.rectangle([402, 400, 403, 650], fill=(255, 255, 255, 128)); blend(L)
for (b, lab, y) in [("A", "Open", 528), ("X", "Close", 560), ("+", "Options", 592)]:
    L = ov(); d = ImageDraw.Draw(L)
    if b != "+": d.ellipse([148, y + 1, 164, y + 17], fill=WH); d.text((152, y + 2), b, font=F_XS, fill=(140, 77, 140, 255))
    else: d.line([150, y + 9, 162, y + 9], fill=WH, width=2); d.line([156, y + 3, 156, y + 15], fill=WH, width=2)
    blend(L); text((172, y), lab, font(500, 16), fill=(255, 255, 255, 217))
acc = (230, 70, 170)
tints = [acc, mix(acc, (250, 184, 76), .55), mix(acc, JR, .55), mix(acc, (140, 102, 242), .55)]
tiles = [("Desarrollador", "Nintendo", "ID 01003BC0000A0000", "studio"), ("Version", "v5.2.0  (upd #9)", "En: microSD", "tag"),
         ("Tamano", "6.4 GB", "Upd 1.1 GB  DLC 1", "disk"), ("Tiempo de juego", "42h 17m", "Ultima vez: 08/12/2026", "clock")]
rects = [(420, 400), (604, 400), (420, 530), (604, 530)]
BG = img.copy()  # the panel's glass shows through the tiles
for i, ((lab, val, sub, gl), (x, y)) in enumerate(zip(tiles, rects)):
    w, h = 172, 118
    shadow(x, y, w, h, 16, .35, 8, 5)
    glass(x, y, w, h, 16, tints[i], 1.0, 1.0)
    L = ov(); ImageDraw.Draw(L).rounded_rectangle([x, y, x + w, y + h], 16, fill=tints[i] + (66,)); blend(L)
    L = ov(); d = ImageDraw.Draw(L); gx, gy = x + 26, y + 28; d.ellipse([gx - 17, gy - 17, gx + 17, gy + 17], fill=(255, 255, 255, 51), outline=(255, 255, 255, 140)); g = WH
    if gl == "clock": d.ellipse([gx - 11, gy - 11, gx + 11, gy + 11], outline=g, width=2); d.line([gx, gy, gx, gy - 7], fill=g, width=2); d.line([gx, gy, gx + 5, gy + 2], fill=g, width=2)
    if gl == "tag": d.rounded_rectangle([gx - 11, gy - 7, gx + 11, gy + 7], 4, outline=g, width=2); d.ellipse([gx - 7.2, gy - 2.2, gx - 2.8, gy + 2.2], fill=g); d.line([gx, gy, gx + 6, gy], fill=g, width=2)
    if gl == "disk":
        for k in range(3): d.rounded_rectangle([gx - 11, gy - 10 + k * 7, gx + 11, gy - 5 + k * 7], 2, fill=g)
    if gl == "studio":
        d.rounded_rectangle([gx - 9, gy - 11, gx + 9, gy + 11], 2, outline=g, width=2)
        for k in range(4): d.rectangle([gx - 5 + (k % 2) * 7, gy - 6 + (k // 2) * 7, gx - 2 + (k % 2) * 7, gy - 3 + (k // 2) * 7], fill=g)
    blend(L)
    if i == 0: paste(art("splatoon2", 40, 40, 10), x + w - 50, y + 10)
    text((x + 12, y + 50), lab, F_XS, fill=(255, 255, 255, 224)); text((x + 12, y + 68), val, font(500, 17)); text((x + 12, y + 94), sub, font(500, 11), fill=(255, 255, 255, 204))
# ---- playing card with a soft drop shadow
cx0, cy0, cw0, ch0 = 150, 34, 196, 300
shadow(cx0, cy0, cw0, ch0, 26, 1.0, 24, 14)
paste(art("splatoon3", cw0, ch0, 26, tint=.45), cx0, cy0)
side = cw0 - 22; ay = cy0 + (ch0 - side) / 2 + 12
L = ov(); d = ImageDraw.Draw(L); d.rounded_rectangle([cx0 + 12, ay + 5, cx0 + 12 + side, ay + 5 + side], 18, fill=(0, 0, 0, 76)); blend(L.filter(ImageFilter.GaussianBlur(3)))
paste(art("splatoon3", side, side, 18), cx0 + 11, ay)
L = ov(); d = ImageDraw.Draw(L); d.rounded_rectangle([cx0, cy0, cx0 + cw0, cy0 + ch0], 26, outline=(255, 255, 255, 230), width=3)
pw = d.textlength("Playing", font=F_SM) + 34; pxx = cx0 + (cw0 - pw) / 2
d.rounded_rectangle([pxx, cy0 + 14, pxx + pw, cy0 + 40], 13, fill=(38, 26, 51, 153), outline=(255, 255, 255, 217), width=1); blend(L)
text((pxx + 17, cy0 + 17), "Playing", F_SM, sh=False)
# ---- folders like the concept + strip
frost(812, 314, 444, 362, 30, 1.0)
folders = [["celeste", "hollow", "hades", "silksong"], ["acnh", "smash", "odyssey", "fe3h"], ["zelda", "stardew", "splatoon2", "splatoon3"], ["fe3h", "zelda", "acnh", "hollow"]]
for f, games in enumerate(folders):
    fx = 830 + (f % 2) * 156; fy = 336 + (f // 2) * 164; fw, fh = 140, 146
    foc = f == 0
    body = mix(bgat(fx + 70, fy + 73), (255, 245, 250), .40)
    tabH, bR, tabW = 16, 20, fw * .46
    shadow(fx, fy + tabH, fw, fh - tabH, bR, .3, 6, 4)
    L = ov(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([fx, fy + tabH, fx + fw, fy + fh], bR, fill=body + (255,))
    d.rounded_rectangle([fx, fy, fx + tabW, fy + tabH + bR], 10, fill=body + (255,))
    d.rectangle([fx, fy + tabH, fx + bR, fy + tabH + bR], fill=body + (255,))
    d.polygon([(fx + tabW - 6, fy + 2.5), (fx + tabW + 12, fy + tabH + .5), (fx + tabW - 6, fy + tabH + .5)], fill=body + (255,))
    d.rounded_rectangle([fx + 12, fy + 4.5, fx + tabW - 14, fy + 12], 3.7, fill=(255, 255, 255, 242))
    for k in range(26): d.line([fx + 12, fy + tabH + 2 + k, fx + fw - 12, fy + tabH + 2 + k], fill=(255, 255, 255, int(41 * (1 - k / 26))))
    d.rounded_rectangle([fx, fy + tabH, fx + fw, fy + fh], bR, outline=(255, 255, 255, 255 if foc else 107), width=3 if foc else 1)
    if f == 0: d.rounded_rectangle([fx + fw - 36, fy + 1, fx + fw - 6, fy + 19], 9, fill=(64, 31, 89, 140)); d.text((fx + fw - 30, fy + 3), "23", font=F_XS, fill=WH)
    blend(L)
    cell = min((fw - 26 - 9) / 2, (fh - tabH - 26 - 9) / 2); gx0 = fx + (fw - (cell * 2 + 9)) / 2; gy0 = fy + tabH + (fh - tabH - (cell * 2 + 9)) / 2
    for k, g in enumerate(games): paste(art(g, int(cell), int(cell), int(cell * .22)), gx0 + (k % 2) * (cell + 9), gy0 + (k // 2) * (cell + 9))
frost(1170, 334, 70, 322, 30, .8)
L = ov(); d = ImageDraw.Draw(L); cx = 1205
d.polygon([(cx - 10, 370), (cx + 10, 370), (cx, 358)], fill=(255, 255, 255, 102)); d.polygon([(cx - 10, 620), (cx + 10, 620), (cx, 632)], fill=WH)
for i in range(4): d.rounded_rectangle([cx - 11 + (i % 2) * 12, 484 + (i // 2) * 12, cx - 1 + (i % 2) * 12, 494 + (i // 2) * 12], 2, fill=WH)
blend(L)
L = ov(); d = ImageDraw.Draw(L); d.rounded_rectangle([440, 684, 840, 712], 14, fill=(30, 10, 45, 150)); blend(L)
text((454, 689), "SIMULACION (PIL) build 4 - no es captura real", F_XS, sh=False)
img.convert("RGB").save(sys.argv[1] if len(sys.argv) > 1 else "/workspace/work/splathome/preview_v3.png")
print("ok")
