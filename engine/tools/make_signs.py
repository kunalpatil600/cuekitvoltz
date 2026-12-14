"""Generate the sign textures for neon scenes: neon-tube text (bright core + glow on black, used as emission) and
backlit shop boards (printed flex: colour field, text, stripe; used as albedo + weak emission).
All names are invented for this project (no real shops or brands).
Run: tts/.venv/bin/python -I engine/tools/make_signs.py  -> engine/assets/signs/*.png + signs.txt (name w h)
"""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "signs")
JP = os.path.join(os.path.dirname(__file__), "..", "assets", "fonts", "NotoSansJP.ttf")   # SIL OFL 1.1
LAT = "/usr/share/fonts/noto/NotoSans-Bold.ttf"
LAT_C = "/usr/share/fonts/noto/NotoSansDisplay-Bold.ttf"


def font(path, size):
    for p in (path, LAT, "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"):
        if os.path.exists(p):
            f = ImageFont.truetype(p, size)
            if p == JP:
                try: f.set_variation_by_name("Bold")
                except Exception: pass
            return f
    return ImageFont.load_default()


def fit(draw, text, path, box_w, box_h):
    s = box_h
    while s > 8:
        f = font(path, s)
        l, t, r, b = draw.textbbox((0, 0), text, font=f)
        if r - l <= box_w and b - t <= box_h:
            return f, (l, t, r, b)
        s -= 2
    return font(path, 8), (0, 0, 8, 8)


def neon(name, lines, col, w, h, frame=None, vertical=False):
    """lines: list of (text, fontpath). Neon tubes: thin bright stroke + wide glow."""
    img = Image.new("RGB", (w, h), (0, 0, 0))
    mask = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(mask)
    pad = int(min(w, h) * 0.12)
    if vertical:   # one glyph per row (Latin letters stacked)
        text, fp = lines[0]
        text = text.replace("ー", "｜")
        n = len(text)
        ch = (h - 2 * pad) // n
        for i, c in enumerate(text):
            f, (l, t, r, b) = fit(d, c, fp, w - 2 * pad, int(ch * 0.85))
            d.text(((w - (r - l)) / 2 - l, pad + i * ch + (ch - (b - t)) / 2 - t), c, font=f, fill=255)
    else:
        n = len(lines)
        lh = (h - 2 * pad) // n
        for i, (text, fp) in enumerate(lines):
            f, (l, t, r, b) = fit(d, text, fp, w - 2 * pad, int(lh * 0.8))
            d.text(((w - (r - l)) / 2 - l, pad + i * lh + (lh - (b - t)) / 2 - t), text, font=f, fill=255)
    if frame is not None:
        m = int(min(w, h) * 0.04)
        d.rounded_rectangle([m, m, w - m, h - m], radius=int(min(w, h) * 0.08), outline=255, width=max(3, m // 2))
    # tube look: hollow-ish core (outline of glyphs is brightest), soft inner and wide outer glow
    core = mask.filter(ImageFilter.GaussianBlur(1.2))
    glow1 = mask.filter(ImageFilter.GaussianBlur(min(w, h) * 0.02))
    glow2 = mask.filter(ImageFilter.GaussianBlur(min(w, h) * 0.06))
    px = img.load(); c0, g1, g2 = core.load(), glow1.load(), glow2.load()
    fr = frame or col
    for y in range(h):
        for x in range(w):
            a, b, c = c0[x, y] / 255, g1[x, y] / 255, g2[x, y] / 255
            # core goes towards white, glow keeps the colour
            r_ = col[0] * (0.55 * b + 0.35 * c) + 255 * 0.75 * a * a + col[0] * 0.5 * a
            g_ = col[1] * (0.55 * b + 0.35 * c) + 255 * 0.75 * a * a + col[1] * 0.5 * a
            b_ = col[2] * (0.55 * b + 0.35 * c) + 255 * 0.75 * a * a + col[2] * 0.5 * a
            px[x, y] = (min(255, int(r_)), min(255, int(g_)), min(255, int(b_)))
    img.save(os.path.join(OUT, name + ".png"))
    return name, w, h


def board(name, lines, bg, fg, w, h, stripe=None, sub=None):
    """Backlit printed shop board."""
    img = Image.new("RGB", (w, h), bg)
    d = ImageDraw.Draw(img)
    # subtle vertical gradient (backlight falls off at the edges)
    for y in range(h):
        k = 1 - 0.25 * abs(y / h - 0.5) * 2
        d.line([(0, y), (w, y)], fill=tuple(int(c * k) for c in bg))
    pad = int(h * 0.1)
    top = pad
    if stripe:
        d.rectangle([0, h - int(h * 0.16), w, h], fill=stripe)
    avail = h - 2 * pad - (int(h * 0.16) if stripe else 0)
    n = len(lines)
    for i, (text, fp, frac) in enumerate(lines):
        lh = int(avail * frac)
        f, (l, t, r, b) = fit(d, text, fp, w - 2 * pad, int(lh * 0.86))
        d.text(((w - (r - l)) / 2 - l, top + (lh - (b - t)) / 2 - t), text, font=f, fill=fg)
        top += lh
    if sub and stripe:
        f, (l, t, r, b) = fit(d, sub, LAT, w - 2 * pad, int(h * 0.12))
        d.text(((w - (r - l)) / 2 - l, h - int(h * 0.16) + (int(h * 0.16) - (b - t)) / 2 - t), sub, font=f, fill=(255, 255, 255))
    # dirt + age: darken randomly with a blurred noise layer
    import random
    random.seed(hash(name) & 0xffff)
    dirt = Image.new("L", (w // 8, h // 8))
    dirt.putdata([random.randint(200, 255) for _ in range((w // 8) * (h // 8))])
    dirt = dirt.resize((w, h), Image.BILINEAR).filter(ImageFilter.GaussianBlur(4))
    img = Image.composite(img, Image.new("RGB", (w, h), (0, 0, 0)), dirt)
    img.save(os.path.join(OUT, name + ".png"))
    return name, w, h


def vending(name, seed, w=360, h=640):
    """Vending machine front: backlit display of plain coloured cans (no labels), price buttons, dark lower panel."""
    import random
    random.seed(seed)
    img = Image.new("RGB", (w, h), (235, 240, 245))
    d = ImageDraw.Draw(img)
    rows, cols = 4, 6
    top, bot = int(h * 0.06), int(h * 0.62)
    cw, rh = (w - 20) / cols, (bot - top) / rows
    pal = [(220, 30, 40), (30, 90, 200), (250, 200, 30), (30, 160, 80), (240, 240, 240), (120, 60, 30), (250, 120, 20), (150, 60, 200)]
    for r in range(rows):
        d.rectangle([6, top + (r + 1) * rh - 8, w - 6, top + (r + 1) * rh - 2], fill=(150, 150, 160))
        for c in range(cols):
            col = random.choice(pal)
            x0, y0 = 10 + c * cw + cw * 0.18, top + r * rh + rh * 0.15
            d.rounded_rectangle([x0, y0, x0 + cw * 0.64, y0 + rh * 0.68], radius=6, fill=col)
            d.rectangle([x0 + 3, y0 + rh * 0.25, x0 + cw * 0.64 - 3, y0 + rh * 0.38], fill=(250, 250, 250))
            d.rectangle([x0 + cw * 0.1, top + (r + 1) * rh - 20, x0 + cw * 0.5, top + (r + 1) * rh - 12], fill=(255, 60, 40) if random.random() < 0.2 else (60, 220, 90))
    d.rectangle([0, bot, w, h], fill=(25, 25, 30))
    d.rectangle([w * 0.62, bot + h * 0.06, w * 0.9, bot + h * 0.16], fill=(10, 10, 10))
    d.rectangle([w * 0.1, h * 0.86, w * 0.9, h * 0.95], fill=(8, 8, 8))
    img.save(os.path.join(OUT, name + ".png"))
    return name, w, h


def main():
    os.makedirs(OUT, exist_ok=True)
    out = []
    PINK, CYAN, YEL, RED, BLUE, GRN, ORG, VIO = (255, 40, 150), (40, 230, 255), (255, 200, 40), (255, 40, 30), (70, 110, 255), (60, 255, 120), (255, 120, 20), (170, 80, 255)
    # neon (emission): vertical = one glyph per row
    out.append(neon("n_ramen_v", [("ラーメン", JP)], RED, 180, 720, vertical=True, frame=YEL))
    out.append(neon("n_izakaya_v", [("居酒屋", JP)], ORG, 180, 560, vertical=True))
    out.append(neon("n_repair_v", [("電脳修理", JP)], CYAN, 180, 720, vertical=True, frame=BLUE))
    out.append(neon("n_hotel_v", [("ホテル月光", JP)], PINK, 180, 860, vertical=True, frame=VIO))
    out.append(neon("n_karaoke_v", [("カラオケ", JP)], VIO, 170, 680, vertical=True))
    out.append(neon("n_yakkyoku_v", [("薬局", JP)], GRN, 180, 400, vertical=True, frame=GRN))
    out.append(neon("n_bar_v", [("BAR", LAT)], BLUE, 150, 450, vertical=True))
    out.append(neon("n_neon", [("ネオン食堂", JP)], PINK, 768, 224, frame=CYAN))
    out.append(neon("n_open", [("営業中", JP)], GRN, 384, 160, frame=GRN))
    out.append(neon("n_yoichi", [("夜市", JP), ("NIGHT MARKET", LAT)], YEL, 512, 384, frame=RED))
    out.append(neon("n_ryu", [("龍", JP)], RED, 320, 320, frame=YEL))
    out.append(neon("n_cyber", [("電子部品", JP), ("PARTS 24H", LAT)], CYAN, 512, 320, frame=BLUE))
    # boards (albedo + weak emission)
    out.append(board("b_ramen", [("らーめん 一番星", JP, 0.65), ("RAMEN • GYOZA • BEER", LAT, 0.35)], (200, 30, 30), (255, 240, 210), 1024, 256, stripe=(20, 20, 24), sub="OPEN 18:00 - 04:00"))
    out.append(board("b_denki", [("電気街 中古", JP, 0.62), ("USED CHIPS • CABLES • MODS", LAT, 0.38)], (20, 20, 28), (60, 240, 255), 1024, 256, stripe=(255, 40, 150), sub="IMPLANTS FITTED"))
    out.append(board("b_yakkyoku", [("くすり 薬局", JP, 0.62), ("PHARMACY 24H", LAT, 0.38)], (20, 140, 70), (255, 255, 255), 1024, 256, stripe=(240, 240, 240)))
    out.append(board("b_sushi", [("寿司 海", JP, 0.7), ("SUSHI", LAT, 0.3)], (245, 240, 228), (30, 30, 40), 768, 256))
    out.append(board("b_pachi", [("ゲーム 夢", JP, 0.65), ("ARCADE • VR", LAT, 0.35)], (250, 200, 30), (150, 20, 30), 1024, 256))
    out.append(board("b_kissa", [("喫茶 青", JP, 0.7), ("COFFEE", LAT, 0.3)], (30, 60, 150), (255, 230, 90), 768, 224))
    out.append(vending("v_vend1", 1))
    out.append(vending("v_vend2", 2))
    with open(os.path.join(OUT, "signs.txt"), "w") as f:
        for n, w, h in out:
            f.write(f"{n} {w} {h}\n")
    print("\n".join(f"{n} {w}x{h}" for n, w, h in out))


if __name__ == "__main__":
    main()
