# SplatHome-NX layout preview (SIMULATION rendered with PIL, not a console capture).
# Needs the eShop icons in ART (not shipped). Usage: python3 splathome_preview.py "#B400E6" "#FAA005" out.png
# Mirrors projects/splathome/src/SplatHomeView.cpp coordinates (1280x720 logical).
import math, random, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 1280, 720
FD = "/workspace/work/splathome/repo/projects/cards/romfs/fonts/"
def font(w, s): return ImageFont.truetype(FD + f"Inter-{w}.ttf", s)
F_BIG, F_SUB, F_SM = font(700, 34), font(500, 20), font(500, 16)

def hexc(h): return tuple(int(h[i:i+2], 16) for i in (1, 3, 5))
def mix(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
def pastel(c): return mix(c, (255, 255, 255), 0.45)

# Joy-Con colours (fallback pair from the code: #2D45E8 / #C8F000)
CL = sys.argv[1] if len(sys.argv) > 1 else "#B400E6"
CR = sys.argv[2] if len(sys.argv) > 2 else "#FAA005"
OUT = sys.argv[3] if len(sys.argv) > 3 else "/workspace/work/splathome/preview.png"
A, B = pastel(hexc(CL)), pastel(hexc(CR))
MID = mix(mix(A, B, 0.5), (255, 199, 230), 0.18)

img = Image.new("RGB", (W, H))
px = img.load()
for y in range(H):
    for x in range(W):
        t = min(1, max(0, x / W * 0.68 + y / H * 0.32))
        px[x, y] = mix(A, MID, t * 2) if t < 0.5 else mix(MID, B, (t - 0.5) * 2)
img = img.convert("RGBA")

def overlay():
    return Image.new("RGBA", (W, H), (0, 0, 0, 0))

def blend(layer):
    global img
    img = Image.alpha_composite(img, layer)

# soft blooms
L = overlay(); d = ImageDraw.Draw(L)
for (cx, cy, r, a) in [(300, 180, 260, 15), (980, 520, 300, 13), (760, 120, 180, 13)]:
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 255, 255, a))
blend(L.filter(ImageFilter.GaussianBlur(40)))

def frost(rect, rad, strength=1.0):
    x, y, w, h = rect
    L = overlay(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x, y + 5, x + w, y + h + 5], rad, fill=(64, 26, 90, 20))
    blend(L.filter(ImageFilter.GaussianBlur(4)))
    L = overlay(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x, y, x + w, y + h], rad, fill=(255, 255, 255, int(61 * strength)),
                        outline=(255, 255, 255, 140), width=2)
    blend(L)

random.seed(7)
ART = "/workspace/work/splathome/art/"
GAMES = [("Splatoon 3", "splatoon2"), ("Zelda BOTW", "zelda"), ("Stardew Valley", "stardew"),
         ("Silksong", "silksong"), ("Kirby Star Allies", "odyssey"), ("Shovel Knight", "celeste"),
         ("Hades II", "hades"), ("Hollow Knight", "hollow"), ("Ooblets", "acnh"),
         ("Fire Emblem Engage", "fe3h"), ("Kirby Air Riders", "splatoon3"), ("Brawlhalla", "smash")]
_cache = {}
def tex256(key):
    # like SplatArtCache: decode the icon and scale to a 256x256 texture
    if key not in _cache:
        _cache[key] = Image.open(ART + key + ".jpg").convert("RGBA").resize((256, 256), Image.LANCZOS)
    return _cache[key]

def art(name, key, w, h, rad, src=None):
    """Real eShop icon, center-cropped to the destination aspect (as drawSplatIcon does)."""
    t = tex256(key)
    tw = th = 256.0
    if src is None:
        aspect = w / max(1, h)
        if aspect < 1: sw, sh = th * aspect, th; sx, sy = (tw - sw) / 2, 0
        else: sw, sh = tw, tw / aspect; sx, sy = 0, (th - sh) / 2
    else:
        sx, sy, sw, sh = src
    t = t.crop((int(sx), int(sy), int(sx + sw), int(sy + sh))).resize((w, h), Image.LANCZOS)
    m = Image.new("L", (w, h), 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], rad, fill=255)
    t.putalpha(m)
    return t

def paste(tile, x, y):
    global img
    L = overlay(); L.paste(tile, (int(x), int(y)), tile); blend(L)

def text(xy, s, f, fill=(255, 255, 255, 255), shadow=True):
    L = overlay(); d = ImageDraw.Draw(L)
    if shadow: d.text((xy[0] + 1, xy[1] + 1.5), s, font=f, fill=(31, 13, 51, 56))
    d.text(xy, s, font=f, fill=fill); blend(L)

# ---- sidebar
SB = (22, 100, 70, 552)
frost(SB, 35, 0.9)
cx = SB[0] + 35
labels = ["user", "news", "eshop", "album", "ctrl", "gear", "power"]
for i in range(7):
    cy = SB[1] + 42 + i * 78
    focus = False
    L = overlay(); d = ImageDraw.Draw(L)
    r = 23
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 255, 255, 77), outline=(255, 255, 255, 140), width=1)
    g = (255, 255, 255, 240)
    k = labels[i]
    if k == "user":
        d.ellipse([cx - 5.5, cy - 10.5, cx + 5.5, cy + .5], fill=g); d.rounded_rectangle([cx - 9, cy + 2, cx + 9, cy + 11], 4, fill=g)
        d.ellipse([cx + 11, cy - 23, cx + 23, cy - 11], fill=(255, 255, 255, 255)); d.ellipse([cx + 12.5, cy - 21.5, cx + 21.5, cy - 12.5], fill=(51, 217, 115, 255))
    elif k == "news":
        d.rounded_rectangle([cx - 11, cy - 9, cx + 11, cy + 9], 3, outline=g, width=2); d.line([cx - 7, cy - 3, cx + 7, cy - 3], fill=g, width=2); d.line([cx - 7, cy + 2, cx + 7, cy + 2], fill=g, width=2)
    elif k == "eshop":
        d.rounded_rectangle([cx - 10, cy - 5, cx + 10, cy + 11], 3, outline=g, width=2); d.arc([cx - 5, cy - 11, cx + 5, cy + 1], 180, 360, fill=g, width=2)
    elif k == "album":
        d.rounded_rectangle([cx - 11, cy - 9, cx + 11, cy + 9], 3, outline=g, width=2); d.polygon([(cx - 8, cy + 6), (cx - 2, cy - 1), (cx + 3, cy + 6)], fill=g); d.ellipse([cx + 2.5, cy - 5.5, cx + 7.5, cy - .5], fill=g)
    elif k == "ctrl":
        d.rounded_rectangle([cx - 11, cy - 10, cx - 2, cy + 10], 4, outline=g, width=2); d.rounded_rectangle([cx + 2, cy - 10, cx + 11, cy + 10], 4, outline=g, width=2)
    elif k == "gear":
        for a in range(8):
            an = a * math.pi / 4; d.line([cx + math.cos(an) * 6, cy + math.sin(an) * 6, cx + math.cos(an) * 11, cy + math.sin(an) * 11], fill=g, width=3)
        d.ellipse([cx - 8, cy - 8, cx + 8, cy + 8], fill=g); d.ellipse([cx - 3.5, cy - 3.5, cx + 3.5, cy + 3.5], fill=(200, 170, 210, 255))
    elif k == "power":
        d.arc([cx - 9, cy - 9, cx + 9, cy + 9], -60, 240, fill=g, width=2); d.line([cx, cy - 12, cx, cy - 2], fill=g, width=2)
    blend(L)

# ---- status (clock, wifi, battery)
text((1062, 29), "3:10", F_SUB)
L = overlay(); d = ImageDraw.Draw(L)
for i in range(3):
    bh = 5 + i * 4; d.rounded_rectangle([1124 + i * 6, 47 - bh, 1128 + i * 6, 47], 1, fill=(255, 255, 255, 242))
d.rounded_rectangle([1164, 31, 1204, 49], 4, outline=(255, 255, 255, 242), width=2); d.rectangle([1205, 36, 1208, 44], fill=(255, 255, 255, 242))
d.rounded_rectangle([1167, 34, 1167 + 34 * .8, 46], 2, fill=(255, 255, 255, 242))
blend(L)
text((1214, 31), "80%", F_SM)

# ---- row header
L = overlay(); d = ImageDraw.Draw(L)
gx, gy = 406, 56
for i in range(4):
    d.rounded_rectangle([gx + (i % 2) * 12, gy + (i // 2) * 12, gx + (i % 2) * 12 + 10, gy + (i // 2) * 12 + 10], 2, fill=(255, 255, 255, 242))
sx = gx + 40
d.polygon([(sx, gy + 8), (sx + 8, gy + 8), (sx + 4, gy + 2)], fill=(255, 255, 255, 255)); d.polygon([(sx, gy + 14), (sx + 8, gy + 14), (sx + 4, gy + 20)], fill=(255, 255, 255, 255))
blend(L)
text((sx + 14, gy - 1), "Recent", F_SUB)

# ---- row icons
X0, Y0, S, G = 404, 104, 186, 16
for i in range(1, 6):
    x = X0 + (i - 1) * (S + G)
    if x > 1262: break
    sel = False  # focus is on the Playing card (m_rowSel = 0)
    s = S * 1.06 if sel else S
    xx = x + (S - s) / 2; yy = Y0 + (S - s) / 2
    L = overlay(); ImageDraw.Draw(L).rounded_rectangle([xx + 2, yy + 6, xx + s + 2, yy + s + 6], 30, fill=(51, 13, 77, 30)); blend(L.filter(ImageFilter.GaussianBlur(5)))
    paste(art(*GAMES[i], int(s), int(s), 30), xx, yy)
    if sel:
        L = overlay(); ImageDraw.Draw(L).rounded_rectangle([xx - 5, yy - 5, xx + s + 5, yy + s + 5], 34, outline=(255, 255, 255, 255), width=4); blend(L)
# clip right edge like the view clip
L = overlay(); blend(L)

# ---- playing card
PC = (168, 26, 214, 330)
L = overlay(); ImageDraw.Draw(L).rounded_rectangle([PC[0] + 3, PC[1] + 8, PC[0] + PC[2] + 3, PC[1] + PC[3] + 8], 28, fill=(51, 13, 77, 40)); blend(L.filter(ImageFilter.GaussianBlur(6)))
paste(art(*GAMES[0], PC[2], PC[3], 28), PC[0], PC[1])
L = overlay(); d = ImageDraw.Draw(L)
d.rounded_rectangle([PC[0], PC[1], PC[0] + PC[2], PC[1] + PC[3]], 28, outline=(255, 255, 255, 255), width=5)
pw = F_SM.getlength("Playing") + 34
px0 = PC[0] + (PC[2] - pw) / 2
d.rounded_rectangle([px0, PC[1] + 14, px0 + pw, PC[1] + 40], 13, fill=(38, 26, 51, 140), outline=(255, 255, 255, 217), width=1)
blend(L)
text((px0 + 17, PC[1] + 17), "Playing", F_SM, shadow=False)

# ---- game panel
GP = (140, 338, 658, 334)
frost(GP, 30)
text((176, 360), GAMES[0][0], F_BIG)
L = overlay(); d = ImageDraw.Draw(L)
d.rounded_rectangle([GP[0] + GP[2] - 58, GP[1] + 18, GP[0] + GP[2] - 30, GP[1] + 50], 7, fill=(255, 255, 255, 235))
blend(L)
f82 = font(500, 16)
tabs = ["Achievements", "News", "DLC"]
for i, t in enumerate(tabs):
    y = 430 + i * 32
    if i == 1:
        w = f82.getlength(t) + 22
        L = overlay(); ImageDraw.Draw(L).rounded_rectangle([166, y - 3, 166 + w, y + 21], 12, fill=(255, 255, 255, 242)); blend(L)
        text((177, y + 1), t, f82, fill=(140, 77, 140, 255), shadow=False)
    else:
        text((176, y), t, f82, fill=(255, 255, 255, 217))
L = overlay(); d = ImageDraw.Draw(L)
d.rectangle([172, 532, 392, 533], fill=(255, 255, 255, 153))
d.rectangle([412, 428, 413, 642], fill=(255, 255, 255, 128))
for (b, y) in [("A", 550), ("X", 582)]:
    d.ellipse([174, y + 1, 190, y + 17], fill=(255, 255, 255, 242))
d.line([176, 623, 188, 623], fill=(255, 255, 255, 217), width=2); d.line([182, 617, 182, 629], fill=(255, 255, 255, 217), width=2)
blend(L)
fA = font(700, 11)
for (b, y) in [("A", 550), ("X", 582)]:
    text((178.5, y + 2.5), b, fA, fill=(140, 77, 140, 255), shadow=False)
for (lab, y) in [("Open", 550), ("Close", 582), ("Options", 614)]:
    text((198, y), lab, font(500, 15), fill=(255, 255, 255, 217))
tiles = [(430, 428), (610, 428), (430, 542), (610, 542)]
tl = ["Noticias (pronto)", "Novedades", "Al dia", "Eventos"]
for i, (x, y) in enumerate(tiles):
    cw = 256 * 0.62; ch = cw * (100 / 166)
    ox = (256 - cw) if (i % 2) else 0; oy = max(0, 256 - ch) if (i // 2) else 0
    paste(art(*GAMES[0], 166, 100, 14, src=(ox, oy, cw, min(ch, 256))), x, y)
    L = overlay(); d = ImageDraw.Draw(L)
    for k in range(30):
        d.line([x, y + 70 + k, x + 166, y + 70 + k], fill=(20, 5, 31, int(140 * k / 30)))
    m = Image.new("L", (W, H), 0); ImageDraw.Draw(m).rounded_rectangle([x, y, x + 166, y + 100], 14, fill=255)
    L.putalpha(Image.composite(L.getchannel("A"), Image.new("L", (W, H), 0), m))
    d = ImageDraw.Draw(L); d.rounded_rectangle([x, y, x + 166, y + 100], 14, outline=(255, 255, 255, 140), width=1)
    blend(L)
    text((x + 9, y + 78), tl[i], font(500, 13), shadow=False)

# ---- folders
FP = (816, 338, 424, 334)
frost(FP, 30)
fx0, fy0, fw, fh = 834, 356, 140, 140
for f in range(4):
    x = fx0 + (f % 2) * (fw + 16); y = fy0 + (f // 2) * (fh + 18)
    focus = False  # region focus is on the row
    L = overlay(); d = ImageDraw.Draw(L)
    d.rounded_rectangle([x + 8, y - 2, x + 8 + fw * .42, y + 16], 7, fill=(255, 255, 255, 102))
    d.rounded_rectangle([x, y + 8, x + fw, y + fh], 18, fill=(255, 255, 255, 77), outline=(255, 255, 255, 255 if focus else 153), width=4 if focus else 1)
    blend(L)
    pad, gap = 12, 8
    cell = (fw - pad * 2 - gap) / 2
    gy0 = y + 8 + (fh - 8 - (cell * 2 + gap)) / 2
    for k in range(4):
        paste(art(*GAMES[(f * 3 + k + 1) % len(GAMES)], int(cell), int(cell), 10),
              x + pad + (k % 2) * (cell + gap), gy0 + (k // 2) * (cell + gap))
    if focus:
        name = "Todos los juegos (12)"
        w = font(500, 13).getlength(name) + 18
        L = overlay(); ImageDraw.Draw(L).rounded_rectangle([x + (fw - w) / 2, y + fh - 14, x + (fw + w) / 2, y + fh + 10], 12, fill=(51, 26, 77, 184)); blend(L)
        text((x + (fw - w) / 2 + 9, y + fh - 10), name, font(500, 13), shadow=False)
SS = (1150, 356, 70, 298)
frost(SS, 30, 0.8)
L = overlay(); d = ImageDraw.Draw(L)
c = SS[0] + 35
d.polygon([(c - 10, SS[1] + 36), (c + 10, SS[1] + 36), (c, SS[1] + 24)], fill=(255, 255, 255, 102))
d.polygon([(c - 10, SS[1] + SS[3] - 36), (c + 10, SS[1] + SS[3] - 36), (c, SS[1] + SS[3] - 24)], fill=(255, 255, 255, 242))
gy = SS[1] + SS[3] / 2 - 11
for i in range(4):
    d.rounded_rectangle([c - 11 + (i % 2) * 12, gy + (i // 2) * 12, c - 1 + (i % 2) * 12, gy + 10 + (i // 2) * 12], 2, fill=(255, 255, 255, 242))
blend(L)

# simulation watermark
text((404, 694), "SIMULACION (PIL, iconos reales de la eShop) del layout de SplatHome-NX - no es una captura de consola", font(500, 12), fill=(255, 255, 255, 200))
img.convert("RGB").save(OUT)
print("ok")
