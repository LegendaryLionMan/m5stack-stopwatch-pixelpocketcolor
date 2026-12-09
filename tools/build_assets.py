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


def clean_title_background(im: Image.Image) -> Image.Image:
    """Replace the square box in bg_title with a circular cosmic viewport."""
    w, h = im.size
    cx, cy = w // 2, h // 2
    r_inner = 380  # ~174 px radius on the 468x468 screen
    px = im.load()

    def hash_cell(gx: int, gy: int) -> int:
        v = ((gx * 73856093) ^ (gy * 19349663) ^ 0x51A7F00D) & 0xFFFFFFFF
        v = ((v >> 16) ^ v) * 0x45D9F3B & 0xFFFFFFFF
        return (v >> 16) ^ v

    for y in range(h):
        dy = y - cy
        for x in range(w):
            dx = x - cx
            d2 = dx * dx + dy * dy
            if d2 <= r_inner * r_inner:
                px[x, y] = (8, 12, 32)
            elif 152 <= x <= w - 152 and 152 <= y <= h - 152:
                # Replace residual square corners with 8x8 pixel-art nebula clusters
                hval = hash_cell(x // 8, y // 8)
                if (hval % 19) == 0:
                    px[x, y] = (242, 106, 134)
                elif (hval % 7) == 0:
                    px[x, y] = (54, 72, 148)
                else:
                    px[x, y] = (22, 28, 72)

    # Sprinkle crisp 4x4 / 8x8 pixel stars inside the circular cosmic dome
    seed = 0x51A7F00D
    count = 0
    while count < 68:
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        sx = 140 + (seed % (w - 280))
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        sy = 140 + (seed % (h - 280))
        if (sx - cx) ** 2 + (sy - cy) ** 2 > (r_inner - 16) ** 2:
            continue
        col = (255, 215, 130) if (seed & 3) == 0 else ((96, 180, 255) if (seed & 3) == 1 else (175, 190, 230))
        sz = 8 if (seed & 7) == 0 else 4
        for dy in range(sz):
            for dx in range(sz):
                if sx + dx < w and sy + dy < h:
                    px[sx + dx, sy + dy] = col
        count += 1
    return im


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
                rgb = clean_title_background(rgb)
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
