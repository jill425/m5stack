"""產生 Core2 選單的背景圖和中文字型，放在 games/console/assets/。

只有修改文字或圖片時才需要執行：
    python3 build.py NotoSansTC_700Bold.ttf [capture.js 的輸出資料夾]
有第 2 個參數時，也會重新產生遊戲的角色圖片（sprites.bin 和 src/sprite_ids.h）。
需要 Pillow。字型：Noto Sans TC（OFL 授權，見 NOTO_SANS_TC_LICENSE.txt）。
圖片來自 iPad 版的 3D 畫面。
"""
import json, pathlib, re, struct, sys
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


# 固定大小的圖片：畫面上的寬度（像素）。其他圖片用 capture.js 的比例。
NATIVE_W = {"CAR": 92, "SHIP": 78}
# 用寬度決定比例的圖片：寬度是幾個遊戲單位
UNIT_W = {"ROCK": 2.3, "GEM": 2.0, "TRIPLE": 2.0, "FIGHTER": 4.2, "SHOT": 1.5, "MOTHER": 15.0, "BALL": 0.6}
UNIT_PPU = {"MOTHER": 12.0, "BALL": 90.0}
PPU = {"PINE": 24, "SNOWPINE": 24, "CACTUS": 24, "STONE": 24, "SIGN": 30, "MAN": 25, "HELMET": 25, "BIG": 25, "GOLD": 25, "MOUND": 25,
       "HOUSE": 12, "TREE": 20, "LAMP": 20, "BUS": 30, "RUN": 38, "JUMP": 38, "SLIDE": 38, "HURDLE": 30, "BAR": 30, "COIN": 38}


def c565(im):
    """RGB 換成 16 位元的顏色。高位元組在前面，和 M5GFX 的畫布相同。"""
    out = bytearray()
    for r, g, b in im.get_flattened_data():
        v = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
        out += bytes((v >> 8, v & 255))
    return bytes(out)


def sprites(src):
    src = pathlib.Path(src)
    items = json.loads((src / "sprites.json").read_text())
    heads, blobs, names = [], [], []
    off = 2 + 2 + (len(items) + 1) * 28

    def add(data):
        nonlocal off
        data += b"\0" * (-len(data) % 4)
        blobs.append(data)
        off += len(data)
        return off - len(data)

    for it in items:
        key = re.sub(r"(B?_\w+|\d+_\d+|\d+)$", "", it["name"])
        key = next((k for k in list(NATIVE_W) + list(UNIT_W) + list(PPU) if it["name"].startswith(k)), key)
        im = Image.open(src / (it["name"] + ".png")).convert("RGBA")
        x0, y0, x1, y1 = im.getchannel("A").getbbox()
        ppu = it["ppu"]
        k = 0.25                                             # capture.js 的圖片是 4 倍大
        if key in NATIVE_W: k = NATIVE_W[key] / (x1 - x0); ppu *= k * 4
        elif key in UNIT_W: ppu = UNIT_PPU.get(key, 30.0); k = ppu * UNIT_W[key] / (x1 - x0)
        elif key in PPU: k = 0.25 * PPU[key] / ppu; ppu = PPU[key]
        mips = []
        for m in (1, 0.5):
            kk = k * m
            w, h = max(1, round((x1 - x0) * kk)), max(1, round((y1 - y0) * kk))
            c = im.crop((x0, y0, x1, y1)).convert("RGBa").resize((w, h), Image.LANCZOS).convert("RGBA")
            a = c.getchannel("A").tobytes()
            mips.append(struct.pack("<HHhhI", w, h, round((it["ax"] - x0) * kk), round((it["ay"] - y0) * kk), add(c565(c.convert("RGB")) + a)))
        heads.append(struct.pack("<HH", round(ppu * 64), 0) + b"".join(mips))
        names.append(it["name"])
    # 雪地的背景：不透明
    b = Image.open(src / "bg_snow.png").convert("RGB").resize((380, 240), Image.LANCZOS).crop((18, 0, 362, 240))
    heads.append(struct.pack("<HH", 64, 1) + struct.pack("<HHhhI", 344, 240, 172, 0, add(c565(b))) * 2)
    names.append("BG_SNOW")
    data = struct.pack("<HH", 0x5053, len(heads)) + b"".join(heads) + b"".join(blobs)
    (OUT / "sprites.bin").write_bytes(data)
    ids = "// 圖片的編號。由 tools/ui_art/build.py 產生，不要手動修改。\n#pragma once\nenum SpriteId {\n"
    ids += "".join(f"  SPR_{n},\n" for n in names) + "  SPR_COUNT\n};\n"
    (GAME / "src" / "sprite_ids.h").write_text(ids, encoding="utf-8")
    print("sprites.bin", len(names), "張", len(data), "bytes")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    menu()
    for n, o, r in [("race", "race.jpg", 3), ("space2", "space.jpg", 1), ("snow", "snow.jpg", 1), ("run", "run.jpg", 1)]:
        ready(n, o, r)
    plain("settings.jpg", 4)
    plain("plain.jpg", 0)
    if len(sys.argv) > 2:
        sprites(sys.argv[2])
    src = "".join(f.read_text(encoding="utf-8") for f in sorted((GAME / "src").glob("*")) if f.name != "web_files.h")
    text = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', src))
    chars = {c for c in text if ord(c) > 126} | {chr(c) for c in range(33, 127)}
    for size, name in [(13, "font13.vlw"), (18, "font18.vlw"), (28, "font28.vlw")]:
        vlw(sys.argv[1], size, chars, name)
    vlw(sys.argv[1], 64, set("0123456789N"), "font64.vlw")
