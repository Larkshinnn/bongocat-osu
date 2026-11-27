#!/usr/bin/env python3
"""Generate keyboard-mode (mode 2) assets with the whale girl as the typing character.

Scene: the maid whale girl typing on her laptop, with room above her for the
speech bubble (drawn by the app, src/mode/key_bubble.cpp) that shows which keys
are pressed. Every key switches her to one of the typing frames; with no key
held she shows the idle frame. The background is a key colour (pure green) and
is cleared with alpha 0, so OBS can make it transparent (see obs-setup.txt).

Character art: frames of the "干活 · 敲代码" animation (electron/assets/coding.gif) from
https://github.com/touche-s/rice-loving-whale (MIT, see tools/whale/LICENSE-rice-loving-whale.txt).
The chosen frames are kept in tools/whale/; re-extract them with:
    python tools/gen_whale_assets.py --extract <path to coding.gif>
(a .webm source also works; it is decoded with imageio-ffmpeg).

How it maps onto the engine:
  bg.png                       empty
  righthand/<i>.png            whole character, a typing frame, for keyboard.righthand[i] (every key)
  righthand/rightup.png        whole character, idle frame
  lefthand/leftup.png          empty (keyboard.lefthand, keyboard.keyboard and face are [])
Writes config.mode2.json (window size, background colour, bubble position).
  characters/whale/            the same frames as a character pack (idle.png, type_<i>.png), which
                               config.mode2.json selects ("keyboard" -> "character": "whale")
Overwrites the bongo cat assets from gen_keyboard_assets.py.
"""
import json
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_keyboard_assets import EXTRA, ROWS  # every key that animates the character

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMG = os.path.join(ROOT, "img", "keyboard")
WHALE = os.path.join(ROOT, "tools", "whale")

IDLE_FRAME = 0                                   # frame numbers in coding.gif (0-based)
TYPING_FRAMES = [14, 18, 19, 30, 32, 41, 48]     # hands in different positions, body steady

W = 480
BUBBLE_AREA = 96          # space above the character for the speech bubble
CHAR_HEIGHT = 300         # character height in the window
BG_RGB = [0, 255, 0]      # key colour for OBS "Color Key"; the clear alpha is 0 for "Allow Transparency"
BUBBLE = {"enable": True, "y": 12, "font_size": 30, "timeout_ms": 2500, "max_chars": 24, "hold_ms": 200}


def char_box():
    """Union of the character's alpha bbox over the stored frames."""
    box = None
    for name in os.listdir(WHALE):
        if name.endswith(".png"):
            b = Image.open(os.path.join(WHALE, name)).split()[3].getbbox()
            box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]),
                                         max(box[2], b[2]), max(box[3], b[3]))
    return box


def extract(path):
    frames = {IDLE_FRAME: "idle"}
    frames.update({f: f"type_{i}" for i, f in enumerate(TYPING_FRAMES)})
    os.makedirs(WHALE, exist_ok=True)
    for name in os.listdir(WHALE):
        if name.endswith(".png"):
            os.remove(os.path.join(WHALE, name))
    if path.lower().endswith(".gif"):
        from PIL import ImageSequence
        all_frames = [f.convert("RGBA") for f in ImageSequence.Iterator(Image.open(path))]
        for f, name in frames.items():
            all_frames[f].save(os.path.join(WHALE, name + ".png"), optimize=True)
    else:
        import subprocess
        import tempfile
        import imageio_ffmpeg
        ff = imageio_ffmpeg.get_ffmpeg_exe()
        with tempfile.TemporaryDirectory() as tmp:
            # libvpx decoder keeps the VP9 alpha channel (the native decoder drops it)
            subprocess.run([ff, "-loglevel", "error", "-c:v", "libvpx-vp9", "-i", path,
                            os.path.join(tmp, "%03d.png")], check=True)
            for f, name in frames.items():
                Image.open(os.path.join(tmp, f"{f + 1:03d}.png")).convert("RGBA").save(
                    os.path.join(WHALE, name + ".png"), optimize=True)
    print("extracted", len(frames), "frames to", WHALE)


def clean_video_alpha(src):
    """Video sources: drop faint alpha noise and stray specks not attached to her."""
    src.putalpha(src.split()[3].point(lambda v: 0 if v < 24 else v))
    try:
        import numpy as np
        from scipy import ndimage
        alpha = np.array(src.split()[3])
        labels, n = ndimage.label(alpha > 0)
        if n > 1:
            sizes = ndimage.sum(np.ones_like(alpha), labels, range(1, n + 1))
            keep = np.isin(labels, 1 + np.flatnonzero(sizes >= 0.02 * sizes.max()))
            src.putalpha(Image.fromarray(np.where(keep, alpha, 0).astype(np.uint8)))
    except ImportError:
        pass


class Layout:
    def __init__(self):
        self.box = char_box()
        self.scale = CHAR_HEIGHT / (self.box[3] - self.box[1])
        self.ox = W / 2 - (self.box[0] + self.box[2]) / 2 * self.scale
        self.oy = BUBBLE_AREA - self.box[1] * self.scale
        self.h = BUBBLE_AREA + CHAR_HEIGHT + 8

    def character(self, name):
        src = Image.open(os.path.join(WHALE, name + ".png")).convert("RGBA")
        if set(src.split()[3].getdata()) - {0, 255}:
            clean_video_alpha(src)   # skipped for 1-bit GIF alpha, where the separate {} are intentional
        src = src.resize((int(src.width * self.scale), int(src.height * self.scale)), Image.LANCZOS)
        canvas = Image.new("RGBA", (W, self.h), (0, 0, 0, 0))
        canvas.alpha_composite(src, (int(self.ox), int(self.oy)))
        return canvas

    def head_top(self):
        """Top of her head (largest shape in the idle frame) in window coordinates."""
        src = Image.open(os.path.join(WHALE, "idle.png")).convert("RGBA")
        alpha = src.split()[3]
        try:
            import numpy as np
            from scipy import ndimage
            labels, n = ndimage.label(np.array(alpha) > 0)
            sizes = ndimage.sum(np.ones(labels.shape), labels, range(1, n + 1))
            ys, xs = np.nonzero(labels == 1 + int(np.argmax(sizes)))
            top = ys.min()
            x = xs[ys <= top + 6].mean()
        except ImportError:
            b = alpha.getbbox()
            top, x = b[1], (b[0] + b[2]) / 2
        return int(self.ox + x * self.scale), int(self.oy + top * self.scale)


def write_pack(idle, frames):
    """characters/whale/: the frames cropped to their combined visible area (what the app imports)."""
    pack = os.path.join(ROOT, "characters", "whale")
    os.makedirs(pack, exist_ok=True)
    for name in os.listdir(pack):
        if name.endswith(".png"):
            os.remove(os.path.join(pack, name))
    box = None
    for im in [idle] + frames:
        b = im.split()[3].point(lambda v: 255 if v > 8 else 0).getbbox()
        box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    idle.crop(box).save(os.path.join(pack, "idle.png"), optimize=True)
    for i, im in enumerate(frames):
        im.crop(box).save(os.path.join(pack, f"type_{i}.png"), optimize=True)


def clear_numbered(folder):
    os.makedirs(folder, exist_ok=True)
    for name in os.listdir(folder):
        if name.endswith(".png") and name[:-4].isdigit():
            os.remove(os.path.join(folder, name))


def main():
    lay = Layout()
    empty = Image.new("RGBA", (1, 1), (0, 0, 0, 0))
    empty.save(os.path.join(IMG, "bg.png"))

    right, left, kb_dir = (os.path.join(IMG, d) for d in ("righthand", "lefthand", "keyboard"))
    for d in (right, left, kb_dir):
        clear_numbered(d)
    lay.character("idle").save(os.path.join(right, "rightup.png"))
    empty.save(os.path.join(left, "leftup.png"))
    frames = [lay.character(f"type_{i}") for i in range(len(TYPING_FRAMES))]
    write_pack(lay.character("idle"), frames)

    # every key -> a typing frame; neighbouring keys get different frames so typing animates
    vks = [vk for row in ROWS for _, _, codes, _ in row for vk in codes] + list(EXTRA)
    cfg_right = []
    for i, vk in enumerate(vks):
        frames[i % len(frames)].save(os.path.join(right, f"{i}.png"))
        cfg_right.append([vk])

    hx, hy = lay.head_top()
    bubble = dict(BUBBLE, x=hx, tail_x=hx, tail_y=max(hy - 2, BUBBLE_AREA - 20))
    kb = {"character": "whale", "keyboard": [], "lefthand": [], "righthand": cfg_right, "face": [], "sounds": [],
          "bubble": bubble}
    lines = ["{", '    "mode": 2,',
             f'    "decoration": {{"window_size": [{W}, {lay.h}], "rgb": {json.dumps(BG_RGB)}}},',
             '    "keyboard": {']
    for i, name in enumerate(kb):
        comma = "," if i < len(kb) - 1 else ""
        lines.append(f'        "{name}": {json.dumps(kb[name], separators=(",", ":"))}{comma}')
    lines += ["    }", "}"]
    with open(os.path.join(ROOT, "config.mode2.json"), "w", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"window {W}x{lay.h}, character entries {len(cfg_right)} over {len(frames)} typing frames, "
          f"bubble tail -> ({hx}, {bubble['tail_y']})")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--extract":
        extract(sys.argv[2])
    else:
        main()
