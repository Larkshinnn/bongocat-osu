#!/usr/bin/env python3
"""Generate full-keyboard assets and config for keyboard mode (mode 2).

Replaces the original game-style key set (arrows / R / ctrl / shift) with a
65% keyboard drawn on the desk, one highlight image per key, and one paw pose
per key for each hand, so every key on the keyboard animates the cat.

Output (relative to BongoCatMver/):
  img/keyboard/bg.png                  cat + desk + keyboard
  img/keyboard/keyboard/<i>.png        highlight for config keyboard.keyboard[i]
  img/keyboard/lefthand/<i>.png        paw for config keyboard.lefthand[i]
  img/keyboard/righthand/<i>.png       paw for config keyboard.righthand[i]
  config.mode2.json                    mode 2 config mapping every key

The first run copies the original bg.png to tools/bg_original.png so the
script can be re-run safely.
Usage: python tools/gen_keyboard_assets.py
"""
import json
import math
import os
import shutil

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMG = os.path.join(ROOT, "img", "keyboard")
BG_ORIGINAL = os.path.join(ROOT, "tools", "bg_original.png")
FONT = os.path.join(ROOT, "Resources", "cat.ttf")

W, H = 612, 354          # scene size (same as the original assets)
SS = 4                   # supersampling factor
U = 23                   # key unit in final pixels
FY = 0.75                # vertical foreshortening of the desk
LINE_TOP, LINE_BOT, SLOPE = 151.0, 157.0, 0.177   # desk line: y = LINE_* + SLOPE * x
THETA = math.atan(SLOPE)
COS, SIN = math.cos(THETA), math.sin(THETA)
GAP = 10                 # space between desk line and keyboard
CX = 312                 # keyboard centre x
CY = LINE_BOT + (GAP + FY * 2.5 * U + SIN * CX) / COS
MARGIN = 4               # local canvas margin (final px)

CYAN = (42, 246, 255, 255)
BLACK = (0, 0, 0, 255)
WHITE = (255, 255, 255, 255)

L, R = "L", "R"   # which paw presses the key (cat's left paw is on the viewer's right)

# (label, width in units, [virtual-key codes], hand). A key with several codes
# gets one config entry per code.
ROWS = [
    [("Esc", 1, [27, 192], L), ("1", 1, [49], L), ("2", 1, [50], L), ("3", 1, [51], L),
     ("4", 1, [52], L), ("5", 1, [53], L), ("6", 1, [54], R), ("7", 1, [55], R),
     ("8", 1, [56], R), ("9", 1, [57], R), ("0", 1, [48], R), ("-", 1, [189], R),
     ("=", 1, [187], R), ("Bksp", 2, [8], R), ("Del", 1, [46], R)],
    [("Tab", 1.5, [9], L), ("Q", 1, [81], L), ("W", 1, [87], L), ("E", 1, [69], L),
     ("R", 1, [82], L), ("T", 1, [84], L), ("Y", 1, [89], R), ("U", 1, [85], R),
     ("I", 1, [73], R), ("O", 1, [79], R), ("P", 1, [80], R), ("[", 1, [219], R),
     ("]", 1, [221], R), ("\\", 1.5, [220], R), ("PgUp", 1, [33], R)],
    [("Caps", 1.75, [20], L), ("A", 1, [65], L), ("S", 1, [83], L), ("D", 1, [68], L),
     ("F", 1, [70], L), ("G", 1, [71], L), ("H", 1, [72], R), ("J", 1, [74], R),
     ("K", 1, [75], R), ("L", 1, [76], R), (";", 1, [186], R), ("'", 1, [222], R),
     ("Enter", 2.25, [13], R), ("PgDn", 1, [34], R)],
    [("Shift", 2.25, [160], L), ("Z", 1, [90, 226], L), ("X", 1, [88], L), ("C", 1, [67], L),
     ("V", 1, [86], L), ("B", 1, [66], L), ("N", 1, [78], R), ("M", 1, [77], R),
     (",", 1, [188], R), (".", 1, [190], R), ("/", 1, [191], R), ("Shift", 1.75, [161], R),
     ("↑", 1, [38], R), ("End", 1, [35], R)],
    [("Ctrl", 1.25, [162], L), ("Win", 1.25, [91], L), ("Alt", 1.25, [164], L),
     ("", 6.25, [32], L), ("Alt", 1, [165], R), ("Win", 1, [92, 93], R), ("Ctrl", 1, [163], R),
     ("←", 1, [37], R), ("↓", 1, [40], R), ("→", 1, [39], R)],
]

# Where along a wide key the paw lands (0 = key's left edge as typed, 1 = right edge).
PAW_AT = {32: 0.2}   # space: left paw hits the end of the bar nearest to it

# Keys that are not drawn: animate the paw over the nearest drawn key (by VK).
EXTRA = {
    112: 49, 113: 50, 114: 51, 115: 52, 116: 53, 117: 54,       # F1-F6  -> 1..6
    118: 55, 119: 56, 120: 57, 121: 48, 122: 189, 123: 187,      # F7-F12 -> 7..=
    45: 46, 36: 33, 44: 46, 145: 46, 19: 46, 144: 33,            # Ins Home PrtSc ScrLk Pause NumLk
    103: 33, 104: 33, 105: 33, 111: 33, 106: 33, 109: 33,        # numpad 7 8 9 / * -
    100: 34, 101: 34, 102: 34, 107: 34,                          # numpad 4 5 6 +
    97: 35, 98: 35, 99: 35, 96: 40, 110: 39,                     # numpad 1 2 3 0 .
}


def to_scene(x_l, y_l):
    """Keyboard-local px (origin at keyboard centre) -> scene px.
    Rotated 180 degrees (the cat faces the keyboard) and tilted with the desk."""
    return (CX - COS * x_l + SIN * FY * y_l,
            CY - SIN * x_l - COS * FY * y_l)


def local_affine():
    """PIL AFFINE coefficients mapping a supersampled scene pixel to a local canvas pixel."""
    ox, oy = 8 * U + MARGIN, 2.5 * U + MARGIN
    return (-COS, -SIN, SS * (COS * CX + SIN * CY + ox),
            SIN / FY, -COS / FY, SS * ((-SIN * CX + COS * CY) / FY + oy))


def layout():
    keys = []
    for r, row in enumerate(ROWS):
        x = 0.0
        for label, w, vks, hand in row:
            keys.append(dict(label=label, x=x, y=float(r), w=w, vks=vks, hand=hand))
            x += w
        assert abs(x - 16) < 1e-6, f"row {r} is {x}u wide"
    for k in keys:
        frac = PAW_AT.get(k["vks"][0], 0.5)
        cx = (k["x"] + k["w"] * frac) * U - 8 * U
        cy = (k["y"] + 0.5) * U - 2.5 * U
        k["center"] = to_scene(cx, cy)
    return keys


def font(size):
    return ImageFont.truetype(FONT, size)


def draw_keys(keys, highlight=None):
    """Render keys on the local canvas. highlight=None draws the whole keyboard
    (white keys, black outline); otherwise only that key, filled cyan."""
    lw, lh = int((16 * U + 2 * MARGIN) * SS), int((5 * U + 2 * MARGIN) * SS)
    img = Image.new("RGBA", (lw, lh), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    pad = 0.08 * U
    for k in keys if highlight is None else [highlight]:
        box = [((k["x"] * U + pad) + MARGIN) * SS, ((k["y"] * U + pad) + MARGIN) * SS,
               (((k["x"] + k["w"]) * U - pad) + MARGIN) * SS, (((k["y"] + 1) * U - pad) + MARGIN) * SS]
        if highlight is None:
            d.rounded_rectangle(box, radius=0.22 * U * SS, fill=WHITE, outline=BLACK, width=int(2.4 * SS))
            ink = BLACK
        else:
            d.rounded_rectangle(box, radius=0.22 * U * SS, fill=CYAN)
            ink = WHITE
        if k["label"]:
            size = 0.62 * U if len(k["label"]) == 1 else 0.40 * U
            f = font(int(size * SS))
            while d.textlength(k["label"], font=f) > (box[2] - box[0]) * 0.86:
                f = font(int(f.size * 0.9))
            d.text(((box[0] + box[2]) / 2, (box[1] + box[3]) / 2), k["label"], font=f, fill=ink, anchor="mm")
    return img


def to_scene_image(local):
    big = local.transform((W * SS, H * SS), Image.AFFINE, local_affine(), resample=Image.BICUBIC)
    return big.resize((W, H), Image.LANCZOS)


def desk_line_top(x):
    return LINE_TOP + SLOPE * x


# ---------------------------------------------------------------- paws
ARM_W_TOP, ARM_W_END = 50, 46
STROKE = 6
EXT = 20      # how far the (unstroked) fill extends up into the body
SHOULDER = {  # base x, allowed x range, how much the shoulder follows the paw
    L: (432, (405, 458), 0.4),
    R: (186, (178, 222), 0.4),
}


def bezier(p0, p1, p2, t):
    a = (1 - t) ** 2
    b = 2 * (1 - t) * t
    c = t * t
    return (a * p0[0] + b * p1[0] + c * p2[0], a * p0[1] + b * p1[1] + c * p2[1])


def norm(v):
    n = math.hypot(*v) or 1.0
    return (v[0] / n, v[1] / n)


def arm_image(hand, target):
    """A white U-shaped arm with black outline from the shoulder to the paw tip at target."""
    base, (lo, hi), follow = SHOULDER[hand]
    sx = min(hi, max(lo, base + follow * (target[0] - base)))
    S = (sx, desk_line_top(sx) - 22)
    r = ARM_W_END / 2
    P = (target[0], target[1] - 7)                      # paw tip on the key edge nearest the cat, so the lit key shows below it
    Q = (S[0], S[1] + 0.55 * max(P[1] - S[1], 10))     # control point: leave the body going down
    end_dir = norm((P[0] - Q[0], P[1] - Q[1]))
    Pc = (P[0] - r * end_dir[0], P[1] - r * end_dir[1])  # centre of the round paw

    n = 40
    pts, widths = [], []
    for i in range(n + 1):
        t = i / n
        pts.append(bezier(S, Q, Pc, t))
        widths.append(ARM_W_TOP + (ARM_W_END - ARM_W_TOP) * t)
    left, right = [], []
    for i, p in enumerate(pts):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, n)]
        tx, ty = norm((b[0] - a[0], b[1] - a[1]))
        nx, ny = -ty, tx
        hw = widths[i] / 2
        left.append((p[0] + nx * hw, p[1] + ny * hw))
        right.append((p[0] - nx * hw, p[1] - ny * hw))
    # semicircle cap from the left side round the front to the right side
    a0 = math.atan2(left[-1][1] - Pc[1], left[-1][0] - Pc[0])
    a1 = math.atan2(right[-1][1] - Pc[1], right[-1][0] - Pc[0])
    front = math.atan2(end_dir[1], end_dir[0])
    sweep = (a1 - a0) % (2 * math.pi)
    if not (0 < (front - a0) % (2 * math.pi) < sweep):
        sweep -= 2 * math.pi
    cap = [(Pc[0] + r * math.cos(a0 + sweep * j / 24), Pc[1] + r * math.sin(a0 + sweep * j / 24))
           for j in range(25)]

    outline = left + cap + right[::-1]
    top_l = (left[0][0], left[0][1] - EXT)
    top_r = (right[0][0], right[0][1] - EXT)

    img = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    sc = lambda ps: [(x * SS, y * SS) for x, y in ps]
    d.polygon(sc([top_l] + outline + [top_r]), fill=WHITE)
    d.line(sc(outline), fill=BLACK, width=STROKE * SS, joint="curve")
    for x, y in (outline[0], outline[-1]):
        rr = STROKE * SS / 2
        d.ellipse([x * SS - rr, y * SS - rr, x * SS + rr, y * SS + rr], fill=BLACK)
    return img.resize((W, H), Image.LANCZOS)


# ---------------------------------------------------------------- main
def original_bg():
    if not os.path.exists(BG_ORIGINAL):   # first run: img/keyboard/bg.png is still the original
        shutil.copyfile(os.path.join(IMG, "bg.png"), BG_ORIGINAL)
    return Image.open(BG_ORIGINAL).convert("RGBA")


def clear_numbered(folder):
    os.makedirs(folder, exist_ok=True)
    for name in os.listdir(folder):
        if name[:-4].isdigit() and name.endswith(".png"):
            os.remove(os.path.join(folder, name))


def main():
    keys = layout()
    by_vk = {vk: k for k in keys for vk in k["vks"]}

    # background: original cat + desk line, old keys erased, new keyboard drawn
    bg = original_bg()
    px = bg.load()
    for x in range(W):
        for y in range(int(math.ceil(LINE_BOT + SLOPE * x)) + 2, H):
            px[x, y] = WHITE
    bg.alpha_composite(to_scene_image(draw_keys(keys)))
    bg.save(os.path.join(IMG, "bg.png"))

    # per-key highlights
    clear_numbered(os.path.join(IMG, "keyboard"))
    cfg_keyboard = []
    for k in keys:
        hl = to_scene_image(draw_keys(keys, highlight=k))
        for vk in k["vks"]:
            hl.save(os.path.join(IMG, "keyboard", f"{len(cfg_keyboard)}.png"))
            cfg_keyboard.append([vk])

    # per-key paws
    cfg_hand = {L: [], R: []}
    folder = {L: os.path.join(IMG, "lefthand"), R: os.path.join(IMG, "righthand")}
    for f in folder.values():
        clear_numbered(f)
    cache = {}
    entries = [(vk, k) for k in keys for vk in k["vks"]] + [(vk, by_vk[a]) for vk, a in EXTRA.items()]
    for vk, k in entries:
        hand = k["hand"]
        key = (hand, k["label"], k["x"], k["y"])
        if key not in cache:
            cache[key] = arm_image(hand, k["center"])
        cache[key].save(os.path.join(folder[hand], f"{len(cfg_hand[hand])}.png"))
        cfg_hand[hand].append([vk])

    cfg = {
        "mode": 2,
        "keyboard": {
            "keyboard": cfg_keyboard,
            "lefthand": cfg_hand[L],
            "righthand": cfg_hand[R],
            "face": [[97], [98], [99], [100]],
            "sounds": [],   # no key sounds (the original mapped drum sounds to Z X , .)
        },
    }
    lines = ['{', '    "mode": 2,', '    "keyboard": {']
    kb = cfg["keyboard"]
    for i, name in enumerate(kb):
        comma = "," if i < len(kb) - 1 else ""
        lines.append(f'        "{name}": {json.dumps(kb[name], separators=(",", ":"))}{comma}')
    lines += ['    }', '}']
    with open(os.path.join(ROOT, "config.mode2.json"), "w", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"keys drawn: {len(keys)}, highlight entries: {len(cfg_keyboard)}, "
          f"left paw entries: {len(cfg_hand[L])}, right paw entries: {len(cfg_hand[R])}")


if __name__ == "__main__":
    main()
