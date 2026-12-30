"""Dessine les jeux de pièces et les plateaux. Les chats, eux, sont dans assets/dessins.txt.
usage: make_art.py assets   (Pillow requis)

Les jeux « bois », « metal », « neon », « pixel », « verre », « bonbon » et « encre » dérivent du jeu
classique (Green Chess, CC BY-SA 3.0) et restent sous cette licence. Le reste est dessiné ici."""
import math
import multiprocessing
import os
import random
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = sys.argv[1]
OUT = ROOT + "/images"
KINDS = "pnbrqk"
SIZE = 200


def save(image, path, colors=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if colors:
        image = image.quantize(colors)
    image.save(path, optimize=True)


def ramp(size, top, bottom):
    image = Image.new("RGB", (1, size[1]))
    for y in range(size[1]):
        k = y / max(1, size[1] - 1)
        image.putpixel((0, y), tuple(int(a + (b - a) * k) for a, b in zip(top, bottom)))
    return image.resize(size)


def stroke(mask, width):
    """Épaissit un masque."""
    for _ in range(width):
        mask = mask.filter(ImageFilter.MaxFilter(3))
    return mask


# --- Pièces -----------------------------------------------------------------
def source(side, kind):  # le jeu d'origine, tel quel
    return Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "classique", f"{side}{kind}.png")).convert("RGBA")


def classic(side, kind):
    return source(side, kind).resize((SIZE, SIZE), Image.LANCZOS)


def rim(image, color, width=5):
    """Contour clair autour d'une pièce noire : elle se détache aussi des cases sombres."""
    edge = image.getchannel("A").point(lambda v: 255 if v > 90 else 0).filter(ImageFilter.GaussianBlur(width * 0.9))
    edge = edge.point(lambda v: max(0, min(255, (v - 28) * 9)))
    back = Image.new("RGBA", image.size, color + (0,))
    back.putalpha(edge)
    return Image.alpha_composite(back, image)


def split(image):
    """Sépare silhouette et traits : la luminosité dit où est le remplissage."""
    alpha = image.getchannel("A")
    light = image.convert("L")
    return alpha, light


def tinted(side, kind, line, top, bottom, texture=None, shine=0.0):
    image = classic(side, kind)
    alpha, light = split(image)
    if side == "b":  # traits clairs sur fond noir : on inverse les rôles
        light = ImageChops.invert(light)
    body = ramp((SIZE, SIZE), top, bottom)
    if texture is not None:
        body = Image.blend(body, texture, 0.45)
    if shine:
        gloss = Image.new("L", (SIZE, SIZE), 0)
        ImageDraw.Draw(gloss).ellipse([-SIZE * 0.25, -SIZE * 0.45, SIZE * 0.72, SIZE * 0.66], fill=int(255 * shine))
        body = Image.composite(Image.new("RGB", body.size, (255, 255, 255)), body, gloss.filter(ImageFilter.GaussianBlur(9)))
    result = Image.composite(body, Image.new("RGB", body.size, line), light)
    result = result.convert("RGBA")
    result.putalpha(alpha)
    return result


def grain(base, dark, seed, size=(SIZE, SIZE), scale=1.0):
    rng = random.Random(seed)
    phase, tilt = rng.random() * 9, rng.uniform(-0.05, 0.05)
    width, height = size
    image = Image.new("RGB", size)
    pixels = image.load()
    waves = [(rng.uniform(0.01, 0.03), rng.uniform(1, 4), rng.random() * 6) for _ in range(3)]
    for y in range(height):
        bend = sum(a * math.sin(y * f + p) for f, a, p in waves)
        for x in range(width):
            v = 0.5 + 0.5 * math.sin((x + y * tilt + bend * 2) * 0.16 / scale + phase + 1.7 * math.sin(x * 0.031 / scale + phase))
            v = 0.75 * v ** 2 + 0.25 * rng.random()
            pixels[x, y] = tuple(int(a + (b - a) * v) for a, b in zip(base, dark))
    return image


def glow(side, kind, color, core):
    image = classic(side, kind)
    alpha, light = split(image)
    if side == "b":
        light = ImageChops.invert(light)
    # Contour lumineux et corps presque noir.
    edge = ImageChops.subtract(alpha, light.point(lambda v: min(255, int(v * 1.25))))
    if side == "b":  # le jeu noir n'a pas de contour : on le tire de la silhouette
        inner = ImageChops.invert(stroke(ImageChops.invert(alpha), 3))
        edge = ImageChops.lighter(edge, ImageChops.subtract(alpha, inner))
    halo = stroke(edge, 1).filter(ImageFilter.GaussianBlur(6)).point(lambda v: min(255, int(v * 1.5)))
    result = Image.new("RGBA", (SIZE, SIZE), color + (0,))
    result.putalpha(halo)
    body = Image.new("RGBA", (SIZE, SIZE), core + (0,))
    body.putalpha(alpha.point(lambda v: int(v * 0.93)))
    result = Image.alpha_composite(result, body)
    line = Image.new("RGBA", (SIZE, SIZE), tuple(min(255, c + 70) for c in color) + (0,))
    line.putalpha(stroke(edge, 1))
    return Image.alpha_composite(result, line)


def pixelated(side, kind):
    small = classic(side, kind).resize((22, 22), Image.BOX)
    fill, line = ((250, 246, 230), (52, 44, 66)) if side == "w" else ((62, 54, 88), (18, 14, 30))
    out = Image.new("RGBA", (22, 22), (0, 0, 0, 0))
    solid = [[small.getpixel((x, y))[3] > 110 for x in range(22)] for y in range(22)]
    for y in range(22):
        for x in range(22):
            if not solid[y][x]:
                continue
            border = any(not (0 <= x + dx < 22 and 0 <= y + dy < 22) or not solid[y + dy][x + dx]
                         for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            r, g, b, _ = small.getpixel((x, y))
            detail = (r + g + b) / 3 < 105 if side == "w" else (r + g + b) / 3 > 120
            color = line if border else (tuple(int(c * 0.6) for c in fill) if side == "w" and detail
                                         else (196, 184, 236) if detail else fill)
            if not border and not detail and x > 11:
                color = tuple(int(c * 0.86) for c in color)
            out.putpixel((x, y), color + (255,))
    if side == "b":  # contour d'un pixel, clair
        inside = lambda x, y: 0 <= x < 22 and 0 <= y < 22 and solid[y][x]
        for y in range(22):
            for x in range(22):
                if not inside(x, y) and any(inside(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    out.putpixel((x, y), (196, 184, 236, 255))
    big = out.resize((198, 198), Image.NEAREST)
    canvas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    canvas.paste(big, (1, 1))
    return canvas


def shapes(draw, kind, s, color):
    """Silhouettes géométriques originales, dans un carré de côté 100 * s."""
    def r(x0, y0, x1, y1, radius=0):
        draw.rounded_rectangle([x0 * s, y0 * s, x1 * s, y1 * s], radius * s, fill=color)

    def c(x, y, q):
        draw.ellipse([(x - q) * s, (y - q) * s, (x + q) * s, (y + q) * s], fill=color)

    def p(*points):
        draw.polygon([(x * s, y * s) for x, y in points], fill=color)
    r(22, 80, 78, 91, 4)
    if kind == "p":
        c(50, 36, 14)
        r(37, 48, 63, 54, 3)
        p((43, 52), (57, 52), (68, 82), (32, 82))
    elif kind == "r":
        r(28, 22, 39, 42, 1)
        r(44.5, 22, 55.5, 42, 1)
        r(61, 22, 72, 42, 1)
        r(28, 32, 72, 45, 2)
        p((34, 44), (66, 44), (70, 82), (30, 82))
    elif kind == "b":
        c(50, 17, 6)
        p((50, 20), (68, 46), (61, 60), (39, 60), (32, 46))
        c(50, 47, 17)
        r(35, 60, 65, 66, 3)
        p((43, 64), (57, 64), (70, 82), (30, 82))
    elif kind == "q":
        for x, y in ((20, 32), (35, 21), (50, 16), (65, 21), (80, 32)):
            c(x, y, 5)
        p((20, 34), (34, 52), (35, 23), (46, 48), (50, 18), (54, 48), (65, 23), (66, 52), (80, 34), (70, 70), (30, 70))
        r(29, 66, 71, 73, 3)
        p((32, 72), (68, 72), (72, 82), (28, 82))
    elif kind == "k":
        r(46.5, 9, 53.5, 32, 1)
        r(39, 15, 61, 21.5, 1)
        c(36, 46, 16)
        c(64, 46, 16)
        p((36, 32), (50, 27), (64, 32), (74, 58), (68, 72), (32, 72), (26, 58))
        p((32, 70), (68, 70), (72, 82), (28, 82))
    else:
        p((40, 18), (47, 25), (60, 28), (71, 42), (74, 62), (73, 82), (32, 82), (36, 68), (48, 56), (47, 51),
          (36, 55), (29, 62), (22, 57), (21, 49), (32, 36), (35, 27))
        c(27, 56, 6)


def flat(kind, fill, line, width, accent=None):
    big = 8
    mask = Image.new("L", (100 * big, 100 * big), 0)
    shapes(ImageDraw.Draw(mask), kind, big, 255)
    mask = mask.resize((SIZE, SIZE), Image.LANCZOS)
    outer = stroke(mask, width)
    result = Image.new("RGBA", (SIZE, SIZE), line + (0,))
    result.putalpha(outer)
    body = Image.new("RGBA", (SIZE, SIZE), fill + (0,))
    body.putalpha(mask)
    result = Image.alpha_composite(result, body)
    if accent:  # ombre portée franche sur la moitié droite
        half = Image.new("L", (SIZE, SIZE), 0)
        ImageDraw.Draw(half).rectangle([SIZE // 2, 0, SIZE, SIZE], fill=255)
        shade = Image.new("RGBA", (SIZE, SIZE), accent + (0,))
        shade.putalpha(ImageChops.multiply(mask, half))
        result = Image.alpha_composite(result, shade)
    draw = ImageDraw.Draw(result)
    if kind == "n":
        draw.ellipse([78, 74, 88, 84], fill=line + (255,))
    if kind == "b":
        draw.line([(100, 72), (100, 108)], fill=line + (255,), width=6)
        draw.line([(84, 88), (116, 88)], fill=line + (255,), width=6)
    return result


def token(kind, side):
    big = 4
    n = SIZE * big
    disc = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    draw = ImageDraw.Draw(disc)
    rim, face, ink = ((206, 176, 120), (250, 240, 218), (74, 48, 28)) if side == "w" else ((22, 24, 30), (66, 72, 86), (244, 236, 214))
    draw.ellipse([n * 0.07, n * 0.09, n * 0.93, n * 0.95], fill=(0, 0, 0, 90))
    draw.ellipse([n * 0.07, n * 0.06, n * 0.93, n * 0.92], fill=rim + (255,))
    draw.ellipse([n * 0.115, n * 0.105, n * 0.885, n * 0.875], fill=face + (255,))
    draw.ellipse([n * 0.15, n * 0.14, n * 0.85, n * 0.84], outline=rim + (255,), width=big * 2)
    glyph = Image.new("L", (100 * big, 100 * big), 0)
    shapes(ImageDraw.Draw(glyph), kind, big, 255)
    glyph = glyph.resize((int(n * 0.58), int(n * 0.58)), Image.LANCZOS)
    disc.paste(Image.new("RGBA", glyph.size, ink + (255,)), (int(n * 0.21), int(n * 0.19)), glyph)
    return disc.resize((SIZE, SIZE), Image.LANCZOS)


def pieces():
    woods = {"w": grain((236, 204, 152), (198, 150, 92), 4), "b": grain((112, 66, 40), (62, 32, 20), 9)}
    for side in "wb":
        for kind in KINDS:
            w = side == "w"
            sets = {
                "classique": source(side, kind),
                "bois": tinted(side, kind, (70, 40, 20) if w else (226, 186, 136), (246, 218, 170) if w else (124, 74, 46),
                               (206, 160, 104) if w else (66, 36, 24), woods[side], 0.16),
                "metal": tinted(side, kind, (92, 66, 16) if w else (206, 214, 226), (255, 240, 178) if w else (104, 114, 130),
                                (204, 150, 46) if w else (34, 40, 52), None, 0.42 if w else 0.2),
                "neon": glow(side, kind, (40, 226, 255) if w else (255, 54, 168), (10, 34, 46) if w else (44, 8, 36)),
                "verre": tinted(side, kind, (90, 140, 176) if w else (150, 196, 226), (252, 254, 255) if w else (44, 74, 108),
                                (186, 218, 238) if w else (12, 24, 46), None, 0.5 if w else 0.22),
                "bonbon": tinted(side, kind, (168, 84, 124) if w else (255, 226, 240), (255, 246, 250) if w else (150, 92, 196),
                                 (255, 192, 216) if w else (92, 48, 150), None, 0.34),
                "encre": tinted(side, kind, (34, 40, 84) if w else (232, 236, 250), (250, 248, 240) if w else (52, 64, 132),
                                (238, 234, 222) if w else (32, 40, 92)),
                "pixel": pixelated(side, kind),
                "minimal": flat(kind, (252, 252, 250) if w else (46, 50, 58), (46, 50, 58) if w else (226, 230, 236), 4 if w else 3,
                                (226, 229, 232) if w else (30, 33, 40)),
                "jetons": token(kind, side),
            }
            rims = {"classique": (255, 255, 255), "bois": (240, 208, 164), "metal": (214, 222, 234), "verre": (176, 216, 242),
                    "bonbon": (255, 230, 242), "encre": (236, 240, 252)}
            for name, image in sets.items():
                if side == "b" and name in rims:
                    image = rim(image, rims[name], image.width / 40)
                save(image, f"{OUT}/pieces/{name}/{side}{kind}.png", None if name in ("neon", "verre", "classique") else 128)


# --- Plateaux texturés --------------------------------------------------------
def marble(base, vein, seed, size):
    rng = random.Random(seed)
    image = Image.new("RGB", (size, size), base)
    layer = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(layer)
    for _ in range(5):
        x, y, a = rng.uniform(0, size), rng.uniform(0, size), rng.uniform(0, 6.3)
        points = []
        for _ in range(46):
            points.append((x, y))
            a += rng.uniform(-0.5, 0.5)
            x += math.cos(a) * size / 22
            y += math.sin(a) * size / 22
        draw.line(points, fill=rng.randint(70, 190), width=rng.choice((1, 2, 3)))
    layer = ImageChops.lighter(layer.filter(ImageFilter.GaussianBlur(1.2)), layer.filter(ImageFilter.GaussianBlur(9)))
    return Image.composite(Image.new("RGB", image.size, vein), image, layer)


def board(name, cell):
    side = 100
    image = Image.new("RGB", (800, 800))
    for i in range(64):
        x, y = i % 8, i // 8
        image.paste(cell((x + y) % 2 == 0, i).resize((side, side)), (x * side, y * side))
    save(image, f"{OUT}/boards/{name}.png", 160)


def felt(light, i):
    rng = random.Random(i)
    base = (214, 224, 196) if light else (52, 108, 78)
    noise = Image.effect_noise((100, 100), 26).convert("L")
    tint = Image.merge("RGB", [noise.point(lambda v, b=b: max(0, min(255, b + (v - 128) // 4))) for b in base])
    return tint.rotate(rng.choice((0, 90, 180, 270)))


def steel(light, i):
    base = (190, 198, 208) if light else (88, 98, 112)
    noise = Image.effect_noise((100, 100), 40).convert("L").resize((800, 100)).crop((0, 0, 100, 100)).filter(ImageFilter.GaussianBlur(0.6))
    image = Image.merge("RGB", [noise.point(lambda v, b=b: max(0, min(255, b + (v - 128) // 6))) for b in base])
    shine = ramp((100, 100), tuple(min(255, c + 22) for c in base), tuple(c - 18 for c in base))
    return Image.blend(image, shine, 0.5)


def night(light, i):
    rng = random.Random(i * 31)
    image = ramp((100, 100), *(((86, 96, 156), (66, 72, 128)) if light else ((34, 34, 76), (22, 20, 54))))
    draw = ImageDraw.Draw(image)
    for _ in range(5 if light else 9):
        x, y, q = rng.randint(3, 96), rng.randint(3, 96), rng.choice((0.5, 0.5, 1))
        draw.ellipse([x - q, y - q, x + q, y + q], fill=(214, 220, 255) if not light else (150, 160, 220))
    return image


def boards():
    board("bois", lambda light, i: grain((228, 190, 138), (204, 160, 106), i, (100, 100), 1.6) if light
          else grain((150, 96, 60), (112, 66, 40), i, (100, 100), 1.6))
    board("marbre", lambda light, i: marble((238, 238, 234), (176, 178, 184), i, 100) if light
          else marble((92, 112, 106), (164, 184, 174), i, 100))
    board("feutre", felt)
    board("acier", steel)
    board("nuit", night)


for step in sys.argv[2:] or ("pieces", "boards"):
    globals()[step]()
