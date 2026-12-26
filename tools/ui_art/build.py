"""產生 Core2 選單的背景圖和中文字型，放在 games/console/assets/。

只有修改選單的文字或圖片時才需要執行：
    python3 build.py NotoSansTC_700Bold.ttf
需要 Pillow。字型：Noto Sans TC（OFL 授權，見 NOTO_SANS_TC_LICENSE.txt）。
圖片來自 iPad 版的 3D 畫面。
"""
import pathlib, re, struct, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = pathlib.Path(__file__).parent
GAME = HERE.parent.parent / "games" / "console"
OUT = GAME / "assets"
K = 4                                   # 先畫 4 倍大再縮小，邊緣才平滑
W, H = 320, 240


def gradient(top, bottom, w=W, h=H):
    g = Image.new("RGB", (1, h))
    for y in range(h):
        g.putpixel((0, y), tuple(round(a + (b - a) * y / (h - 1)) for a, b in zip(top, bottom)))
    return g.resize((w * K, h * K), Image.BICUBIC)


def pill(img, x, y, w, h, r, color, alpha):
    m = Image.new("L", img.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([x * K, y * K, (x + w) * K - 1, (y + h) * K - 1], r * K, fill=alpha)
    img.paste(Image.new("RGB", img.size, color), (0, 0), m)


def save(img, name):
    img.resize((W, H), Image.LANCZOS).save(OUT / name, quality=93, subsampling=0)


def art(name):
    return Image.open(HERE / f"{name}.jpg").convert("RGB")


def menu():
    bg = gradient((30, 38, 78), (9, 11, 26))
    crops = [("race", 100, 118), ("space", 72, 112), ("snow", 10, 75), ("run", 92, 130)]     # 以 400x300 計算
    for i, (n, cx, cy) in enumerate(crops):
        x, y, w, h = 6 + (i & 1) * 157, 32 + (i >> 1) * 92, 151, 86
        a = art(n)
        s = a.width / 400
        c = a.crop((int(cx * s), int(cy * s), int((cx + 220) * s), int((cy + 220 * h / w) * s))).resize((w * K, h * K), Image.LANCZOS)
        shade = Image.new("L", (1, h))
        for k in range(h):
            shade.putpixel((0, k), int(max(0, (k - h * .5) / (h * .5)) ** .8 * 225))
        c.paste(Image.new("RGB", c.size, (6, 8, 20)), (0, 0), shade.resize(c.size, Image.BICUBIC))
        m = Image.new("L", c.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, c.width - 1, c.height - 1], 10 * K, fill=255)
        bg.paste(c, (x * K, y * K), m)
    save(bg, "menu.jpg")


def rows(img, n):
    for i in range(n):
        pill(img, 6, 32 + i * 42, 308, 38, 10, (8, 11, 28), 190)


def ready(name, out, n):
    a = art(name).resize((W * K, H * K), Image.LANCZOS)
    dark = Image.new("L", (1, H))
    for y in range(H):
        dark.putpixel((0, y), 190 if y < 28 else int(40 + max(0, (y - 130) / 110) * 190))
    a.paste(Image.new("RGB", a.size, (6, 8, 20)), (0, 0), dark.resize(a.size, Image.NEAREST))
    rows(a, n)
    if n == 1:
        pill(a, 6, 132, 308, 40, 10, (8, 11, 28), 190)      # 操作說明
    save(a, out)


def plain(out, n):
    a = gradient((30, 38, 78), (9, 11, 26))
    if n:
        rows(a, n)
    save(a, out)


def vlw(ttf, size, chars, out):
    """M5GFX 使用的平滑字型格式（VLW）。每個點有 256 階透明度。"""
    f = ImageFont.truetype(ttf, size)
    ascent, descent = round(size * .88), round(size * .22)
    table, bits = [], []
    for ch in sorted(chars):
        l, t, r, b = f.getbbox(ch, anchor="ls")
        w, h = max(r - l, 0), max(b - t, 0)
        if w and h:
            im = Image.new("L", (w, h), 0)
            ImageDraw.Draw(im).text((-l, -t), ch, font=f, fill=255, anchor="ls")
            bits.append(im.tobytes())
        table.append(struct.pack(">7i", ord(ch), h, w, round(f.getlength(ch)), -t, l, 0))
    data = struct.pack(">6i", len(table), 11, size, 0, ascent, descent) + b"".join(table) + b"".join(bits)
    (OUT / out).write_bytes(data)
    print(out, len(table), "字", len(data), "bytes")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    menu()
    for n, o, r in [("race", "race.jpg", 3), ("space2", "space.jpg", 1), ("snow", "snow.jpg", 1), ("run", "run.jpg", 1)]:
        ready(n, o, r)
    plain("settings.jpg", 4)
    plain("plain.jpg", 0)
    src = (GAME / "src" / "main.cpp").read_text(encoding="utf-8")
    text = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', src))
    chars = {c for c in text if ord(c) > 126} | {chr(c) for c in range(33, 127)}
    for size, name in [(13, "font13.vlw"), (18, "font18.vlw"), (28, "font28.vlw")]:
        vlw(sys.argv[1], size, chars, name)
