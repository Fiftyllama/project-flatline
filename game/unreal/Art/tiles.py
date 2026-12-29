"""Paints the 64 x 64 textures of the retro look into Art/tiles. Every tile repeats seamlessly. Needs numpy and Pillow:
    python Art/tiles.py
The order of TILES is the layer number in the texture array, so only append."""
from pathlib import Path

import numpy as np
from PIL import Image

N = 64
OUT = Path(__file__).resolve().parent / "tiles"
Y, X = np.mgrid[0:N, 0:N]


def rng(seed):
    return np.random.default_rng(seed)


def noise(seed, cells=8, octaves=3):
    """Repeating smooth noise, 0 to 1."""
    total, weight = np.zeros((N, N)), 0
    for o in range(octaves):
        c = min(N, cells * 2 ** o)
        grid = rng(seed + o).random((c, c))
        fx, fy = X * c / N, Y * c / N
        x0, y0 = fx.astype(int), fy.astype(int)
        tx, ty = fx - x0, fy - y0
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        g = lambda i, j: grid[i % c, j % c]
        layer = (g(y0, x0) * (1 - tx) + g(y0, x0 + 1) * tx) * (1 - ty) + (g(y0 + 1, x0) * (1 - tx) + g(y0 + 1, x0 + 1) * tx) * ty
        total += layer / 2 ** o
        weight += 1 / 2 ** o
    total /= weight
    return (total - total.min()) / (total.max() - total.min())


def flat(color):
    return np.ones((N, N, 3)) * np.array(color, float)


def shade(img, amount):
    return img * np.asarray(amount)[..., None]


def mix(a, b, t):
    t = np.asarray(t)[..., None]
    return a * (1 - t) + b * t


def grain(img, seed, amount=0.12):
    return shade(img, 1 + (rng(seed).random((N, N)) - 0.5) * 2 * amount)


def rows(period):
    return Y % period


def cols(period):
    return X % period


def dirty(img, seed, color=(48, 38, 28), low=0.55, strength=0.7):
    return mix(img, flat(color), np.clip((noise(seed, 4) - low) / (1 - low), 0, 1) * strength)


def gunmetal():
    img = shade(flat((58, 60, 64)), 0.85 + 0.3 * noise(1, 4))
    scratches = (rng(2).random((N, N)) > 0.985)
    img = mix(img, flat((130, 130, 128)), scratches * 0.6)
    return grain(img, 3, 0.08)


def steel_worn():
    img = shade(flat((112, 112, 108)), 0.75 + 0.4 * noise(4, 6))
    return grain(dirty(img, 5, (70, 45, 28), 0.6, 0.8), 6, 0.1)


def wood_stock():
    waves = 0.5 + 0.5 * np.sin((Y + 5 * noise(7, 2, 2)) * 2 * np.pi / 8)
    return grain(shade(mix(flat((92, 56, 30)), flat((58, 33, 18)), waves), 0.85 + 0.25 * noise(8, 4)), 9, 0.08)


def rubber():
    return grain(shade(flat((30, 30, 31)), 0.8 + 0.4 * noise(10, 8)), 11, 0.1)


def cloth():
    """Light grey, tinted with the side's colour."""
    weave = 1 - 0.09 * ((X + Y) % 2)
    folds = 0.78 + 0.35 * noise(12, 4)
    return grain(shade(flat((196, 192, 180)), weave * folds), 13, 0.07)


def cloth_patch():
    img = cloth()
    blots = noise(14, 5, 2)
    img = mix(img, img * 0.6, (blots > 0.56) * 1.0)
    return mix(img, img * 1.2, (blots < 0.3) * 0.7)


def webbing():
    img = shade(flat((92, 82, 58)), 0.8 + 0.3 * noise(15, 6))
    img = shade(img, np.where(rows(16) < 2, 0.55, 1.0) * np.where(rows(16) == 2, 1.25, 1.0))
    return grain(img, 16, 0.1)


def leather():
    return grain(shade(flat((66, 44, 30)), 0.65 + 0.6 * noise(17, 8)), 18, 0.1)


def skin():
    return grain(shade(flat((164, 120, 94)), 0.86 + 0.22 * noise(19, 5)), 20, 0.04)


def face():
    """Seen from the front, filling the tile."""
    img = grain(shade(flat((160, 116, 90)), 0.92 + 0.12 * noise(21, 5)), 22, 0.03)
    cx = np.abs(X - 31.5)
    img = shade(img, 1 - 0.45 * np.clip((cx - 17) / 14, 0, 1))                                    # cheeks turn away
    img = shade(img, np.where((Y > 22) & (Y < 31) & (cx > 4) & (cx < 17), 0.62, 1.0))           # sockets
    img = mix(img, flat((40, 26, 20)), ((Y > 20) & (Y < 24) & (cx > 4) & (cx < 15)) * 0.6)      # brows
    img = mix(img, flat((176, 160, 142)), ((Y > 25) & (Y < 29) & (cx > 6) & (cx < 13)) * 0.9)
    img = mix(img, flat((26, 24, 24)), ((Y > 24) & (Y < 29) & (cx > 8) & (cx < 11.6)) * 1.0)
    img = shade(img, np.where((cx < 4) & (Y > 26) & (Y < 40), 1.1, 1.0))                          # nose
    img = shade(img, np.where((cx < 5) & (Y >= 39) & (Y < 42), 0.6, 1.0))
    img = mix(img, flat((92, 46, 40)), ((Y > 46) & (Y < 49) & (cx < 8)) * 0.9)
    stubble = ((Y > 40) & (rng(23).random((N, N)) > 0.45) & ~((Y > 45) & (Y < 50) & (cx < 9)))
    img = mix(img, flat((58, 44, 38)), stubble * 0.22)
    return dirty(img, 24, (60, 44, 34), 0.62, 0.6)


def bandage():
    img = shade(flat((196, 186, 160)), 0.85 + 0.2 * noise(25, 5))
    img = shade(img, np.where((Y + X // 4) % 10 < 1, 0.6, 1.0))
    return grain(dirty(img, 26, (110, 62, 44), 0.66, 0.6), 27, 0.06)


def paint_green():
    img = shade(flat((82, 90, 60)), 0.85 + 0.25 * noise(28, 3))
    img = dirty(img, 29, (92, 52, 26), 0.66, 0.9)
    return grain(img, 30, 0.07)


def rust():
    img = mix(flat((104, 56, 28)), flat((58, 36, 26)), noise(31, 6))
    return grain(mix(img, flat((140, 82, 40)), (noise(32, 10, 2) > 0.7) * 0.6), 33, 0.12)


def corrugated():
    wave = 0.72 + 0.38 * np.sin(X * 2 * np.pi / 8)
    img = shade(flat((112, 114, 112)), wave)
    streak = np.clip((noise(34, 8, 2) * 0.5 + rng(35).random((1, N)).repeat(N, 0) * 0.6 - 0.45) * 2, 0, 1)
    return grain(mix(img, flat((104, 58, 30)) * wave[..., None], streak * 0.85), 36, 0.07)


def concrete():
    img = shade(flat((124, 121, 113)), 0.78 + 0.35 * noise(37, 4, 4))
    img = shade(img, np.where(rows(32) == 0, 0.66, 1.0))
    pits = rng(38).random((N, N)) > 0.975
    return grain(shade(img, np.where(pits, 0.6, 1.0)), 39, 0.07)


def brick():
    row = Y // 8
    shifted = (X + (row % 2) * 8) % 16
    joint = (Y % 8 == 0) | (shifted == 0)
    ids = (row * 7 + ((X + (row % 2) * 8) // 16) % 4 * 3) % 32
    tone = rng(40).random(32)[ids]
    img = mix(flat((116, 62, 46)), flat((78, 44, 36)), tone)
    img = mix(img, flat((104, 98, 88)), joint * 1.0)
    return grain(dirty(img, 41, (34, 30, 28), 0.5, 0.75), 42, 0.1)


def plaster():
    img = shade(flat((150, 142, 122)), 0.8 + 0.28 * noise(43, 4, 4))
    img = shade(img, 1 - 0.3 * (np.abs(noise(44, 3, 3) - 0.5) < 0.02))                          # cracks
    return grain(dirty(img, 83, (112, 102, 84), 0.5, 0.35), 45, 0.06)


def planks():
    board = X // 16
    tone = np.array([0.95, 0.78, 1.05, 0.86])[board]
    lines = 0.85 + 0.2 * np.sin((X + 3 * noise(46, 3, 2)) * 2 * np.pi / 4)
    img = shade(flat((104, 86, 64)), tone * lines)
    return grain(dirty(shade(img, np.where(cols(16) == 0, 0.35, 1.0)), 47, (44, 40, 36), 0.55, 0.6), 48, 0.09)


def sandbag():
    img = shade(flat((132, 118, 86)), (0.82 + 0.3 * noise(49, 5)) * (1 - 0.13 * ((X // 2 + Y // 2) % 2)))
    return grain(dirty(img, 50, (70, 56, 38), 0.5, 0.7), 51, 0.09)


def mud():
    img = mix(flat((86, 70, 50)), flat((50, 41, 31)), noise(52, 4, 4))
    wet = noise(53, 5, 2) < 0.24
    img = mix(img, flat((72, 72, 68)), wet * 0.6)
    return grain(img, 54, 0.12)


def grass():
    img = mix(flat((82, 80, 48)), flat((54, 56, 36)), noise(55, 6, 3))
    blades = rng(56).random((N, N))
    blades = np.maximum(blades, np.roll(blades, 1, 0))
    img = shade(img, 0.78 + 0.45 * blades)
    return mix(img, mud(), np.clip((noise(57, 6, 3) - 0.5) * 3, 0, 1) * 0.6)


def asphalt():
    img = shade(flat((104, 101, 95)), 0.8 + 0.3 * noise(58, 4, 4))
    crack = np.abs(noise(59, 4, 2) - 0.5) < 0.014
    return grain(shade(mix(img, mud(), np.clip((noise(60, 5, 3) - 0.55) * 3, 0, 1) * 0.6), np.where(crack, 0.45, 1.0)), 61, 0.12)


def tarp():
    img = shade(flat((84, 84, 62)), 0.72 + 0.45 * noise(62, 3, 2))
    return grain(shade(img, np.where(cols(32) < 2, 0.65, 1.0)), 63, 0.06)


def glass():
    img = mix(flat((34, 42, 44)), flat((84, 98, 98)), np.clip((X - Y + 20) % 64 / 90.0, 0, 1))
    return grain(dirty(img, 64, (70, 62, 48), 0.55, 0.7), 65, 0.05)


def tread():
    lug = ((X + np.abs(Y % 16 - 8)) % 12) < 7
    return grain(shade(flat((44, 41, 38)), np.where(lug, 1.1, 0.55)), 66, 0.12)


def bark():
    img = shade(flat((70, 60, 50)), 0.6 + 0.6 * noise(67, 8, 2)[Y // 6 % N, X])
    return grain(img, 68, 0.14)


def brass():
    return grain(shade(flat((168, 124, 58)), 0.75 + 0.35 * noise(69, 6)), 70, 0.08)


def white_steel():
    img = shade(flat((158, 160, 152)), 0.85 + 0.2 * noise(71, 4))
    img = shade(img, np.where((rows(32) == 0) | (cols(32) == 0), 0.6, 1.0))
    return grain(dirty(img, 72, (96, 62, 40), 0.7, 0.8), 73, 0.05)


def warning():
    stripe = (X + Y) % 32 < 16
    img = mix(flat((38, 36, 34)), flat((170, 128, 34)), stripe * 1.0)
    return grain(dirty(img, 74, (60, 44, 32), 0.5, 0.8), 75, 0.08)


def screen():
    img = shade(flat((22, 46, 40)), np.where(rows(4) == 0, 0.6, 1.0))
    trace = np.abs(Y - (32 + 12 * np.sin(X / 5.0) * np.exp(-((X - 34) / 9.0) ** 2) * 1.6)) < 1.2
    return mix(img, flat((96, 220, 170)), trace * 1.0)


def blood():
    return grain(shade(flat((96, 12, 10)), 0.6 + 0.6 * noise(76, 6)), 77, 0.08)


def meat():
    img = mix(flat((132, 44, 40)), flat((178, 128, 112)), (noise(78, 6, 2) > 0.62) * 0.8)
    return grain(shade(img, 0.75 + 0.4 * noise(79, 8)), 80, 0.06)


def bone_white():
    return grain(shade(flat((186, 176, 150)), 0.8 + 0.25 * noise(81, 6)), 82, 0.05)


def overcast():
    """Low cloud, in greys; coloured by the sky material."""
    n = noise(84, 3, 5)
    return flat((255, 255, 255)) * (0.25 + 0.75 * np.clip(n * 1.15 - 0.05, 0, 1))[..., None]


def plain():
    return flat((255, 255, 255))


def fatigues():
    """Worn cloth, tinted with the side's colour: painted creases with a lit edge, over broad blots."""
    img = shade(flat((200, 195, 182)), (1 - 0.07 * ((X + Y) % 2)) * (0.86 + 0.2 * noise(85, 4)))
    blots = noise(86, 4, 2)
    img = mix(img, img * np.array((0.62, 0.6, 0.55)), (blots > 0.57) * 1.0)
    img = mix(img, img * np.array((0.8, 0.84, 0.78)), ((noise(87, 5, 2) > 0.6) & (blots <= 0.57)) * 1.0)
    for i, (at, lean, reach) in enumerate(((6, 6, 30), (19, -8, 26), (31, 5, 36), (44, -5, 24), (55, 8, 32))):
        along = (X - (i * 23) % N) % N
        crease = (at + lean * np.sin(along / N * 2 * np.pi)).round() % N
        inside = along < reach
        img = shade(img, np.where(inside & ((Y - crease) % N < 2), 0.6, 1.0))
        img = shade(img, np.where(inside & ((Y - crease) % N == N - 1), 1.22, 1.0))
    return grain(dirty(img, 88, (92, 78, 58), 0.6, 0.45), 89, 0.05)


def creased(img, dark=0.66, light=1.16):
    for i, (at, lean, reach) in enumerate(((8, 5, 28), (24, -7, 30), (39, 6, 24), (54, -5, 34))):
        along = (X - (i * 19) % N) % N
        crease = (at + lean * np.sin(along / N * 2 * np.pi)).round() % N
        img = shade(img, np.where((along < reach) & ((Y - crease) % N < 2), dark, 1.0))
        img = shade(img, np.where((along < reach) & ((Y - crease) % N == N - 1), light, 1.0))
    return img


def canvas():
    """Plain heavy work cloth, tinted with the side's colour. No pattern: nobody here is in uniform."""
    img = shade(flat((206, 200, 188)), (1 - 0.06 * ((X + Y) % 2)) * (0.88 + 0.18 * noise(95, 4)))
    return grain(dirty(creased(img), 96, (96, 80, 60), 0.62, 0.35), 97, 0.05)


def denim():
    img = shade(flat((74, 82, 98)), (1 - 0.12 * ((X + 2 * Y) % 4 == 0)) * (0.82 + 0.3 * noise(98, 3)))
    return grain(dirty(creased(img, 0.7, 1.25), 99, (84, 72, 56), 0.62, 0.4), 100, 0.06)


def hair():
    """Grey strands, coloured by the shade and the model."""
    img = shade(flat((92, 66, 44)), 0.6 + 0.55 * noise(101, 5) * (1 - 0.35 * (X % 3 == 0)))
    return grain(img, 102, 0.1)


def knit():
    return grain(shade(flat((150, 146, 138)), np.where(X % 4 < 2, 1.0, 0.72) * (1 - 0.15 * (Y % 3 == 0))), 103, 0.06)


def face_plain():
    """A tired, clean-shaven face: painted eyes, brows, nose shadow and mouth."""
    img = skin().astype(float)

    def patch(x0, x1, y0, y1, color, a=1.0):
        inside = (X >= x0) & (X < x1) & (Y >= y0) & (Y < y1)
        return mix(img, flat(color), inside * a)
    for c in (18, 46):
        img = patch(c - 7, c + 7, 16, 25, (120, 78, 60), 0.35)
        img = patch(c - 6, c + 6, 12, 15, (62, 44, 32), 0.9)
        img = patch(c - 5, c + 5, 18, 23, (214, 206, 192))
        img = patch(c - 2, c + 2, 18, 23, (42, 46, 44))
        img = patch(c - 5, c + 5, 17, 18, (48, 32, 26))
    img = patch(27, 37, 34, 36, (118, 74, 58), 0.6)
    img = patch(22, 42, 46, 48, (112, 56, 48), 0.85)
    img = patch(25, 39, 50, 51, (126, 82, 64), 0.5)
    return img


def face_rough():
    """The same with a few days' beard."""
    beard = np.where((Y > 38) & ((Y > 44) | (X < 16) | (X > 47)) & ~((Y >= 45) & (Y < 49) & (X > 21) & (X < 43)), 0.55 + 0.25 * noise(104, 6), 1.0)
    return shade(face_plain(), beard)


TILES = [gunmetal, steel_worn, wood_stock, rubber, cloth, cloth_patch, webbing, leather, skin, face, bandage, paint_green, rust, corrugated, concrete, brick,
         plaster, planks, sandbag, mud, grass, asphalt, tarp, glass, tread, bark, brass, white_steel, warning, screen, blood, meat, bone_white, plain, overcast, fatigues, canvas, denim, hair, knit, face_plain, face_rough]
NAMES = [t.__name__ for t in TILES]


def quantise(img):
    """The console's 15-bit colour, with its ordered dither."""
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.5
    img = img + np.tile(bayer, (N // 4, N // 4))[..., None] * 7
    return (np.clip(np.round(img / 255 * 31), 0, 31) / 31 * 255).astype(np.uint8)


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    sheet = Image.new("RGB", (8 * 136, (len(TILES) + 7) // 8 * 136), (20, 20, 20))
    for i, tile in enumerate(TILES):
        image = Image.fromarray(tile().astype(np.uint8) if tile is plain else quantise(tile()))
        image.save(OUT / f"{i:02d}_{tile.__name__}.png")
        sheet.paste(image.resize((128, 128), Image.NEAREST), (i % 8 * 136 + 4, i // 8 * 136 + 4))
    sheet.save(OUT.parent / "tiles_sheet.png")
    print(len(TILES), "tiles")
