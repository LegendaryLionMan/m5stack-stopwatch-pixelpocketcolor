#!/usr/bin/env python3
# ---------------------------------------------------------------------------
#  build_assets.py — PIXELPOCKET COLOR asset compiler
#
#  Converts the mmx-generated media in 02. Implementation/firmware/assets/raw/ into LVGL v9
#  ready C headers under 02. Implementation/firmware/src/assets/:
#
#    assets/raw/images/bg_*.png    ->  src/assets/img_bg.h
#                                     233x233 RGB565 (little endian, no swap)
#    assets/raw/images/pet_*.png   ->  src/assets/img_portraits.h
#                                     48x48 ARGB8888 (memory order B,G,R,A)
#    assets/raw/audio/sfx_*.mp3    ->  src/assets/sfx_voice.h
#                                     11025 Hz mono 8-bit unsigned PCM
#
#  Byte order notes (verified against LVGL 9.6 + M5GFX 0.3.0):
#
#    * RGB565  - LVGL stores it as a native uint16 with the standard
#                packing (r5 << 11 | g6 << 5 | b5) in host byte order.
#                M5GFX' rgb565_t uses the identical bit layout, so the same
#                buffer can be pushed to the AMOLED panel without any
#                byte swapping.  LV_COLOR_16_SWAP is not enabled in either
#                lv_conf, so plain RGB565 is correct for both targets.
#
#    * ARGB8888 - LVGL's lv_color32_t is { blue, green, red, alpha } so the
#                bytes in memory are B, G, R, A.
#
#  Every asset is emitted as a `const uint8_t` array plus a ready made
#  `lv_image_dsc_t` / PCM descriptor so the UI layer only has to reference
#  them.
#
#  Usage:  python tools/build_assets.py [--raw <dir>] [--out <dir>]
#          (paths default to the firmware folder; --check verifies only)
# ---------------------------------------------------------------------------
from __future__ import annotations

import argparse
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    sys.exit("Pillow is required:  python -m pip install pillow")

# --------------------------------------------------------------------------
# Configuration
# --------------------------------------------------------------------------
BG_SIZE = 234          # background sprite sheet size (234 * 2 = 468 = screen)
PORTRAIT_SIZE = 48     # starter portrait badge size
VOICE_RATE = 11025     # Hz, mono, 8 bit unsigned PCM
VOICE_TARGET_DBFS = -1.0

BACKGROUNDS = [
    ("bg_day", "bg_day"),
    ("bg_sunset", "bg_sunset"),
    ("bg_night", "bg_night"),
    ("bg_evolve", "bg_evolve"),
    ("bg_title", "bg_title"),
]

SPECIES = [
    "Pyrobit", "Aquapup", "Leafkin", "Voltkit", "Ghosted",
    "Mechapod", "Starling", "Slimey", "Draclet", "Pebblex",
]

VOICE_CLIPS = [
    "hatch", "eat", "levelup", "evolve", "legend",
    "happy", "clean", "sleep", "sick", "alert",
]


# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------
def retro_quantise_rgb(img: Image.Image, colors: int = 32) -> Image.Image:
    """Quantise an RGB image to a crisp per-image retro palette (no dithering)."""
    return (
        img.convert("RGB")
        .quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        .convert("RGB")
    )


def rgb565_bytes(img: Image.Image) -> bytes:
    """Pack an RGB image into little endian RGB565 (r5<<11 | g6<<5 | b5)."""
    out = bytearray()
    for r, g, b in img.convert("RGB").get_flattened_data():
        out += struct.pack("<H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    return bytes(out)


def rgb565a8_bytes(img: Image.Image) -> bytes:
    """Pack an RGBA image into LVGL planar RGB565A8 (RGB565 plane + A8 plane)."""
    rgb_plane = bytearray()
    a_plane = bytearray()
    for r, g, b, a in img.convert("RGBA").get_flattened_data():
        rgb_plane += struct.pack("<H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
        a_plane.append(255 if a >= 128 else 0)
    return bytes(rgb_plane) + bytes(a_plane)


def _hash2(x: int, y: int, salt: int) -> int:
    v = ((x * 73856093) ^ (y * 19349663) ^ salt) & 0xFFFFFFFF
    v = (((v >> 16) ^ v) * 0x45D9F3B) & 0xFFFFFFFF
    v = (((v >> 16) ^ v) * 0x45D9F3B) & 0xFFFFFFFF
    return (v >> 16) ^ v


def _value_noise(x: float, y: float, cell: int, salt: int) -> float:
    """Smooth 0..1 value noise from integer hashes (deterministic)."""
    gx, gy = int(x // cell), int(y // cell)
    fx, fy = (x / cell) - gx, (y / cell) - gy
    fx = fx * fx * (3 - 2 * fx)
    fy = fy * fy * (3 - 2 * fy)

    def h(ix: int, iy: int) -> float:
        return (_hash2(ix, iy, salt) & 0xFFFF) / 65535.0

    top = h(gx, gy) * (1 - fx) + h(gx + 1, gy) * fx
    bot = h(gx, gy + 1) * (1 - fx) + h(gx + 1, gy + 1) * fx
    return top * (1 - fy) + bot * fy


def procedural_title_background(size: int = BG_SIZE) -> Image.Image:
    """Pixel-art night sky for the title screen, generated at sprite scale.

    The previous title art was an AI image with garbled text in a box; this
    replaces it with a deterministic scene: a dithered dusk gradient, soft
    nebula clouds, a star field with a few cross sparkles and a rolling
    horizon at the bottom of the round dial.  Same input, same bytes.
    """
    bayer = (
        (0, 8, 2, 10),
        (12, 4, 14, 6),
        (3, 11, 1, 9),
        (15, 7, 13, 5),
    )
    sky = [
        (6, 8, 26), (10, 12, 38), (16, 16, 54), (26, 20, 70),
        (40, 24, 84), (60, 28, 96), (88, 34, 104), (122, 42, 108),
        (160, 56, 110), (204, 82, 112), (236, 120, 110),
    ]
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            # Gradient position with a slow wave so the bands are not flat.
            g = (y / (size - 1)) ** 1.35 * (len(sky) - 1)
            g += (_value_noise(x, y, 28, 0x0B5E55ED) - 0.5) * 1.1
            neb = _value_noise(x, y, 22, 0x2F6B8A11) * 0.6 + _value_noise(x, y, 9, 0x13579BDF) * 0.4
            if neb > 0.58 and y < size * 0.78:
                g += (neb - 0.58) * 4.0
            threshold = (bayer[y & 3][x & 3] + 0.5) / 16.0
            idx = int(g) + (1 if (g - int(g)) > threshold else 0)
            idx = max(0, min(len(sky) - 1, idx))
            px[x, y] = sky[idx]

    # Rolling twin horizons (far hills lighter, near hills darker).
    for x in range(size):
        far = int(size * 0.80 + 7 * _value_noise(x, 0, 30, 0x77AA11) + 4 * _value_noise(x, 3, 11, 0x1234))
        near = int(size * 0.87 + 9 * _value_noise(x, 9, 38, 0xABCDEF) + 3 * _value_noise(x, 7, 13, 0x4321))
        for y in range(far, size):
            px[x, y] = (46, 22, 70) if y < near else (20, 12, 40)
        px[x, far] = (98, 46, 112)
        if near < size:
            px[x, near] = (58, 26, 86)

    # Stars: only above the horizon, denser at the top of the sky.
    horizon = int(size * 0.80)
    star_cols = ((255, 236, 180), (180, 214, 255), (255, 180, 214), (236, 236, 255))
    for y in range(horizon - 4):
        for x in range(size):
            h = _hash2(x, y, 0x5EEDC0DE)
            chance = 52 + int(y * 1.3)
            if h % chance == 0:
                px[x, y] = star_cols[(h >> 8) & 3]
    sparkles = 0
    seed = 0x51A7F00D
    while sparkles < 9:
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        sx = 20 + (seed >> 8) % (size - 40)
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        sy = 16 + (seed >> 8) % (horizon - 40)
        if (sx - size / 2) ** 2 + (sy - size / 2) ** 2 > (size / 2 - 14) ** 2:
            continue
        col = star_cols[sparkles & 3]
        arm = 2 + (seed & 1)
        for d in range(-arm, arm + 1):
            px[sx + d, sy] = col
            px[sx, sy + d] = col
        px[sx, sy] = (255, 255, 255)
        sparkles += 1
    # A pixel moon in the upper right.
    mx, my, mr = int(size * 0.73), int(size * 0.24), 11
    for y in range(my - mr, my + mr + 1):
        for x in range(mx - mr, mx + mr + 1):
            d = (x - mx) ** 2 + (y - my) ** 2
            if d <= mr * mr:
                inner = (x - mx + 5) ** 2 + (y - my - 3) ** 2
                px[x, y] = (255, 232, 170) if inner > (mr - 2) ** 2 else (255, 246, 214)
            elif d <= (mr + 3) ** 2 and ((x + y) & 1) == 0:
                px[x, y] = tuple(min(255, c + 40) for c in px[x, y])
    return img


def extract_clean_portrait(im: Image.Image, target_size: int) -> Image.Image:
    """Flood-fill exterior backdrop to transparent, crop tightly, and resize NEAREST."""
    from collections import deque

    work = im.convert("RGB").resize((256, 256), Image.Resampling.NEAREST)
    w, h = work.size
    px = work.load()
    corners = [px[0, 0], px[w - 1, 0], px[0, h - 1], px[w - 1, h - 1]]
    bg_r = sum(c[0] for c in corners) // 4
    bg_g = sum(c[1] for c in corners) // 4
    bg_b = sum(c[2] for c in corners) // 4

    def is_bg(x: int, y: int, tol: int = 100) -> bool:
        r, g, b = px[x, y]
        return (abs(r - bg_r) + abs(g - bg_g) + abs(b - bg_b)) < tol

    visited = [[False] * w for _ in range(h)]
    q: deque[tuple[int, int]] = deque()
    for x in range(w):
        for y in (0, h - 1):
            if is_bg(x, y):
                visited[y][x] = True
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not visited[y][x] and is_bg(x, y):
                visited[y][x] = True
                q.append((x, y))

    while q:
        x, y = q.popleft()
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < w and 0 <= ny < h and not visited[ny][nx] and is_bg(nx, ny):
                visited[ny][nx] = True
                q.append((nx, ny))

    # Also strip subtle 1-2 px halo fringe bordering transparent pixels
    for _ in range(2):
        to_clear = []
        for y in range(h):
            for x in range(w):
                if visited[y][x]:
                    continue
                r, g, b = px[x, y]
                if (r + g + b) < 160:
                    continue  # Preserve dark outlines
                if is_bg(x, y, tol=155):
                    for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                        if 0 <= nx < w and 0 <= ny < h and visited[ny][nx]:
                            to_clear.append((x, y))
                            break
        for x, y in to_clear:
            visited[y][x] = True

    fg_pts = [(x, y) for y in range(h) for x in range(w) if not visited[y][x]]
    if not fg_pts:
        return Image.new("RGBA", (target_size, target_size), (0, 0, 0, 0))

    minx = min(p[0] for p in fg_pts)
    maxx = max(p[0] for p in fg_pts)
    miny = min(p[1] for p in fg_pts)
    maxy = max(p[1] for p in fg_pts)

    # Quantise foreground colours cleanly while keeping vibrant species hues
    quant = retro_quantise_rgb(work, colors=48)
    qpx = quant.load()

    rgba = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    apx = rgba.load()
    for y in range(h):
        for x in range(w):
            if not visited[y][x]:
                r, g, b = qpx[x, y]
                apx[x, y] = (r, g, b, 255)

    # Center inside a square crop with ~6% margin
    bw = maxx - minx + 1
    bh = maxy - miny + 1
    side = int(max(bw, bh) * 1.12)
    cx = (minx + maxx) // 2
    cy = (miny + maxy) // 2
    x0 = cx - side // 2
    y0 = cy - side // 2

    square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    src_x0 = max(0, x0)
    src_y0 = max(0, y0)
    src_x1 = min(w, x0 + side)
    src_y1 = min(h, y0 + side)
    crop = rgba.crop((src_x0, src_y0, src_x1, src_y1))
    square.paste(crop, (src_x0 - x0, src_y0 - y0))
    return square.resize((target_size, target_size), Image.Resampling.NEAREST)


def c_array(data: bytes, name: str, per_line: int = 16) -> str:
    lines = []
    for i in range(0, len(data), per_line):
        chunk = data[i:i + per_line]
        lines.append("    " + ", ".join(f"0x{v:02x}" for v in chunk) + ",")
    body = "\n".join(lines)
    return f"static const uint8_t {name}[] = {{\n{body}\n}};\n"


def guard(name: str) -> str:
    return f"__PIXELPOCKET_{name.upper()}_H__"


def image_dsc(name: str, cf: str, w: int, h: int, stride: int, pixels: str) -> str:
    """Emit a `const lv_image_dsc_t` descriptor.

    The initialiser uses *nested* designated initialisers
    (`.header = { .magic = ... }`) instead of the C99 chained form
    (`.header.magic = ...`).

    Chained designators are a C99 feature that no C++ compiler accepts, and
    this project is pure C++ - the descriptor headers are included by
    src/assets/assets.cpp, which is compiled as C++ by both PlatformIO
    environments.  The nested form is valid C99 *and* C++17 and later, so the
    generated headers stay usable from both languages.

    The trailing `reserved` padding members of lv_image_dsc_t are left out on
    purpose: LVGL 9.2 has a single one, LVGL 9.3 .. 9.6 have two, so naming
    them would tie the generated header to one specific LVGL release while
    platformio.ini only asks for lvgl@^9.2.0.  Omitting them is what the
    upstream LVGL image converter does as well, and the surrounding
    `-Wmissing-field-initializers` pragma keeps the build warning free.

    The member order follows the little endian layout of lv_image_header_t
    (magic, cf, flags, w, h, stride, reserved_2), which is what C++20
    requires for designated initialisers and what both build targets use.
    """
    return (
        f"const lv_image_dsc_t {name} = {{\n"
        f"    .header = {{\n"
        f"        .magic = LV_IMAGE_HEADER_MAGIC,\n"
        f"        .cf = {cf},\n"
        f"        .flags = 0,\n"
        f"        .w = {w},\n"
        f"        .h = {h},\n"
        f"        .stride = {stride},\n"
        f"        .reserved_2 = 0,\n"
        f"    }},\n"
        f"    .data_size = sizeof({pixels}),\n"
        f"    .data = {pixels},\n"
        f"}};\n"
    )


# The lv_image_dsc_t descriptors leave LVGL's trailing `reserved` padding
# members out (their number differs between LVGL releases), which is exactly
# what -Wmissing-field-initializers complains about.  The warning is muted
# for the descriptor block only; everything else in the file stays checked.
WARN_PRAGMA_PUSH = (
    "#if defined(__GNUC__) || defined(__clang__)\n"
    "#pragma GCC diagnostic push\n"
    "#pragma GCC diagnostic ignored \"-Wmissing-field-initializers\"\n"
    "#endif"
)

WARN_PRAGMA_POP = (
    "#if defined(__GNUC__) || defined(__clang__)\n"
    "#pragma GCC diagnostic pop\n"
    "#endif"
)


# --------------------------------------------------------------------------
# Backgrounds
# --------------------------------------------------------------------------
def build_backgrounds(raw_dir: str, missing: list) -> tuple[int, dict, str]:
    src_dir = os.path.join(raw_dir, "images")
    total = 0
    sizes: dict = {}
    parts = [
        "// ---------------------------------------------------------------",
        "//  img_bg.h - AUTO GENERATED by tools/build_assets.py",
        "//  Do not edit by hand; re-run the compiler instead.",
        "//",
        "//  234x234 RGB565 full-screen backgrounds (little endian, no swap).",
        "// ---------------------------------------------------------------",
        "#ifndef " + guard("img_bg"),
        "#define " + guard("img_bg"),
        "",
        "#include <stdint.h>",
        "",
        '#include "lvgl.h"',
        "",
        WARN_PRAGMA_PUSH,
        "",
    ]

    for fname, sym in BACKGROUNDS:
        path = os.path.join(src_dir, f"{fname}.png")
        if not os.path.exists(path):
            missing.append(path)
            continue
        with Image.open(path) as im:
            rgb = im.convert("RGB")
            if fname == "bg_title":
                # Procedural pixel art (the raw image carries garbled text).
                rgb = procedural_title_background(BG_SIZE)
            else:
                rgb = rgb.resize((BG_SIZE, BG_SIZE), Image.Resampling.NEAREST)
                rgb = retro_quantise_rgb(rgb, colors=32)
        data = rgb565_bytes(rgb)
        total += len(data)
        sizes[fname] = len(data)

        parts.append(c_array(data, f"{sym}_pixels"))
        parts.append(
            image_dsc(
                f"img_{sym}",
                "LV_COLOR_FORMAT_RGB565",
                BG_SIZE,
                BG_SIZE,
                BG_SIZE * 2,
                f"{sym}_pixels",
            )
        )
    parts.append(WARN_PRAGMA_POP)
    parts.append("#endif  // " + guard("img_bg"))
    parts.append("")

    return total, sizes, "\n".join(parts)


# --------------------------------------------------------------------------
# Portraits
# --------------------------------------------------------------------------
def build_portraits(raw_dir: str, missing: list) -> tuple[int, dict, str]:
    src_dir = os.path.join(raw_dir, "images")
    total = 0
    sizes: dict = {}
    parts = [
        "// ---------------------------------------------------------------",
        "//  img_portraits.h - AUTO GENERATED by tools/build_assets.py",
        "//  Do not edit by hand; re-run the compiler instead.",
        "//",
        "//  48x48 RGB565A8 starter portrait badges with flood-fill alpha mask.",
        "// ---------------------------------------------------------------",
        "#ifndef " + guard("img_portraits"),
        "#define " + guard("img_portraits"),
        "",
        "#include <stdint.h>",
        "",
        '#include "lvgl.h"',
        "",
        WARN_PRAGMA_PUSH,
        "",
    ]

    for sp in SPECIES:
        path = os.path.join(src_dir, f"pet_{sp}.png")
        if not os.path.exists(path):
            missing.append(path)
            continue
        with Image.open(path) as im:
            rgba = extract_clean_portrait(im, PORTRAIT_SIZE)

        data = rgb565a8_bytes(rgba)
        total += len(data)
        sizes[f"pet_{sp}"] = len(data)

        parts.append(c_array(data, f"portrait_{sp}_pixels"))
        parts.append(
            image_dsc(
                f"img_portrait_{sp}",
                "LV_COLOR_FORMAT_RGB565A8",
                PORTRAIT_SIZE,
                PORTRAIT_SIZE,
                PORTRAIT_SIZE * 2,
                f"portrait_{sp}_pixels",
            )
        )

    parts.append(WARN_PRAGMA_POP)
    parts.append("#endif  // " + guard("img_portraits"))
    parts.append("")

    return total, sizes, "\n".join(parts)


# --------------------------------------------------------------------------
# Voice clips
# --------------------------------------------------------------------------
def decode_mp3(path: str) -> bytes:
    """Decode an mp3 to 11025 Hz mono 8-bit unsigned PCM via ffmpeg."""
    cmd = [
        "ffmpeg", "-v", "error", "-i", path,
        "-f", "u8", "-acodec", "pcm_u8", "-ac", "1", "-ar", str(VOICE_RATE),
        "-",
    ]
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if res.returncode != 0:
        raise RuntimeError(f"ffmpeg failed on {path}: {res.stderr.decode(errors='replace')}")
    return res.stdout


def trim_and_normalise(pcm: bytes) -> bytes:
    """Trim leading/trailing silence and normalise to -1 dBFS."""
    if not pcm:
        return pcm
    thresh = 6  # unsigned 8 bit, ~ -36 dBFS
    start = 0
    while start < len(pcm) and pcm[start] < thresh:
        start += 1
    end = len(pcm)
    while end > start and pcm[end - 1] < thresh:
        end -= 1
    pcm = pcm[start:end]
    if not pcm:
        return pcm

    peak = max(pcm)
    # Convert to signed for a proper peak measurement.
    signed = [s - 128 for s in pcm]
    abs_peak = max(abs(s) for s in signed)
    if abs_peak == 0:
        return b""
    target = int(127.0 * (10.0 ** (VOICE_TARGET_DBFS / 20.0)))
    gain = target / abs_peak
    gain = min(gain, 8.0)  # never boost noise floor more than 8x
    out = bytearray()
    for s in signed:
        v = int(round(s * gain))
        v = max(-128, min(127, v))
        out.append(v + 128)
    return bytes(out)


def build_voice(raw_dir: str, missing: list) -> tuple[int, dict, str]:
    src_dir = os.path.join(raw_dir, "audio")
    total = 0
    sizes: dict = {}
    parts = [
        "// ---------------------------------------------------------------",
        "//  sfx_voice.h - AUTO GENERATED by tools/build_assets.py",
        "//  Do not edit by hand; re-run the compiler instead.",
        "//",
        "//  mmx generated mascot voice clips:",
        "//      11025 Hz, mono, 8 bit unsigned PCM",
        "// ---------------------------------------------------------------",
        "#ifndef " + guard("sfx_voice"),
        "#define " + guard("sfx_voice"),
        "",
        "#include <stdint.h>",
        "",
        f"#define SFX_VOICE_SAMPLE_RATE {VOICE_RATE}",
        "",
        "typedef struct {",
        "    const uint8_t * data;",
        "    uint32_t       length;",
        "    uint32_t       sample_rate;",
        "} sfx_voice_t;",
        "",
    ]

    for clip in VOICE_CLIPS:
        path = os.path.join(src_dir, f"sfx_{clip}.mp3")
        if not os.path.exists(path):
            missing.append(path)
            continue
        pcm = trim_and_normalise(decode_mp3(path))
        if not pcm:
            missing.append(f"{path} (decoded to silence)")
            continue
        total += len(pcm)
        sizes[f"sfx_{clip}"] = len(pcm)
        parts.append(c_array(pcm, f"sfx_{clip}_pcm", per_line=20))
        parts.append(
            f"const sfx_voice_t sfx_{clip} = {{\n"
            f"    .data = sfx_{clip}_pcm,\n"
            f"    .length = sizeof(sfx_{clip}_pcm),\n"
            f"    .sample_rate = SFX_VOICE_SAMPLE_RATE,\n"
            f"}};\n"
        )

    parts.append("#endif  // " + guard("sfx_voice"))
    parts.append("")

    return total, sizes, "\n".join(parts)


# --------------------------------------------------------------------------
# Entry point
# --------------------------------------------------------------------------
def read_normalised(path: str) -> str | None:
    """File text with CRLF folded to LF (git may check headers out as CRLF)."""
    if not os.path.exists(path):
        return None
    with open(path, "r", encoding="utf-8", newline="") as fh:
        return fh.read().replace("\r\n", "\n")


def main() -> int:
    ap = argparse.ArgumentParser(description="PIXELPOCKET COLOR asset compiler")
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    firmware = os.path.join(root, "02. Implementation", "firmware")
    ap.add_argument("--raw", default=os.path.join(firmware, "assets", "raw"))
    ap.add_argument("--out", default=os.path.join(firmware, "src", "assets"))
    ap.add_argument("--check", action="store_true",
                    help="verify the headers in --out match the raw media; write nothing")
    args = ap.parse_args()

    print("=" * 66)
    print(" PIXELPOCKET COLOR - asset compiler" + (" (check)" if args.check else ""))
    print("=" * 66)

    # Build every header in memory first.  A missing input used to be skipped
    # while the header was still overwritten without its symbols, which broke
    # the next firmware build although this tool reported success.
    missing: list = []
    bg_total, bg_sizes, bg_text = build_backgrounds(args.raw, missing)
    pt_total, pt_sizes, pt_text = build_portraits(args.raw, missing)
    vo_total, vo_sizes, vo_text = build_voice(args.raw, missing)
    if missing:
        print("  FAIL: raw media missing or unusable; no header was written:")
        for path in missing:
            print(f"      {path}")
        return 1

    outputs = {"img_bg.h": bg_text, "img_portraits.h": pt_text, "sfx_voice.h": vo_text}

    if args.check:
        stale = [name for name, text in outputs.items()
                 if read_normalised(os.path.join(args.out, name)) != text]
        if stale:
            for name in stale:
                print(f"  FAIL: {os.path.join(args.out, name)} is out of date "
                      "(run: python tools/build_assets.py)")
            return 1
        for name in outputs:
            print(f"  OK: {os.path.join(args.out, name)} is up to date")
        return 0

    os.makedirs(args.out, exist_ok=True)
    for name, text in outputs.items():
        with open(os.path.join(args.out, name), "w", encoding="utf-8") as fh:
            fh.write(text)

    print(f"  backgrounds : {len(bg_sizes)} files, {bg_total:>8,} bytes")
    for k, v in sorted(bg_sizes.items()):
        print(f"      {k:<20} {v:>8,}")
    print(f"  portraits   : {len(pt_sizes)} files, {pt_total:>8,} bytes")
    for k, v in sorted(pt_sizes.items()):
        print(f"      {k:<20} {v:>8,}")
    print(f"  voice clips : {len(vo_sizes)} files, {vo_total:>8,} bytes")
    for k, v in sorted(vo_sizes.items()):
        print(f"      {k:<20} {v:>8,}")

    grand = bg_total + pt_total + vo_total
    budget = 1_500_000
    print("-" * 66)
    print(" FLASH SIZE REPORT")
    print("-" * 66)
    print(f"  {'images':<24}{bg_total + pt_total:>12,} bytes")
    print(f"  {'audio':<24}{vo_total:>12,} bytes")
    print(f"  {'TOTAL':<24}{grand:>12,} bytes  ({grand / 1024.0:.1f} KiB)")
    print(f"  {'BUDGET':<24}{budget:>12,} bytes  ({budget / 1024.0:.1f} KiB)")
    print(f"  {'HEADROOM':<24}{budget - grand:>12,} bytes  ({(budget - grand) / 1024.0:.1f} KiB)")
    print("-" * 66)

    if grand > budget:
        print(f"  FAIL: assets exceed the {budget / 1024.0:.0f} KiB budget by "
              f"{grand - budget:,} bytes")
        return 1

    print(f"  OK: total assets are {100.0 * grand / budget:.1f}% of the budget")
    print("=" * 66)
    return 0


if __name__ == "__main__":
    sys.exit(main())
