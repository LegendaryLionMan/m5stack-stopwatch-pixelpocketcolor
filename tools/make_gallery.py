"""Build the boilerplate's 6-shot README gallery in qa_screenshots/.

PixelPocket Colour keeps its pixel-exact simulator references in
``03. Testing/visual-references/`` (compared by tools/qa_native.ps1).  The
boilerplate gallery names are fixed, so they are derived from those
references and from headless-browser captures of the owner pages:

  01_watch_idle.png        <- 02_stage_day.png  (home habitat)
  02_watch_running.png     <- 04_minigame.png   (Berry Catch in play)
  03_watch_paused.png      <- 08_aod_dim.png    (Always-On Display)
  04_quick_reference.png   <- quick-reference.html at 1120x850
  05_companion_mobile.png  <- companion/index.html at 390x844 @2x
  06_companion_desktop.png <- companion/index.html at 1280x800

01..03 are 468x468 RGBA with the round-panel mask applied, so the corners
are transparent.  Needs Pillow and Chrome/Edge (see check_owner_card.py).

    python tools/make_gallery.py
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
from check_owner_card import browser_path  # noqa: E402

REFERENCES = ROOT / "03. Testing" / "visual-references"
GALLERY = ROOT / "qa_screenshots"
SIZE = 468

ROUND_SHOTS = {
    "01_watch_idle.png": "02_stage_day.png",
    "02_watch_running.png": "04_minigame.png",
    "03_watch_paused.png": "08_aod_dim.png",
}
PAGE_SHOTS = (
    ("04_quick_reference.png", "quick-reference.html", 1120, 850, 1),
    ("05_companion_mobile.png", "companion/index.html", 390, 844, 2),
    ("06_companion_desktop.png", "companion/index.html", 1280, 800, 1),
)


def round_mask() -> Image.Image:
    # Draw at 4x and downsample for an anti-aliased rim; the corners stay 0.
    big = Image.new("L", (SIZE * 4, SIZE * 4), 0)
    ImageDraw.Draw(big).ellipse((0, 0, SIZE * 4 - 1, SIZE * 4 - 1), fill=255)
    return big.resize((SIZE, SIZE), Image.LANCZOS)


def build_round(out_dir: Path) -> None:
    mask = round_mask()
    for name, source in ROUND_SHOTS.items():
        img = Image.open(REFERENCES / source).convert("RGBA")
        if img.size != (SIZE, SIZE):
            raise ValueError(f"{source} is {img.size}, expected {SIZE}x{SIZE}")
        img.putalpha(mask)
        img.save(out_dir / name, optimize=True)
        print(f"  {name:<26} <- {source}")


def build_pages(out_dir: Path) -> None:
    browser = browser_path()
    with tempfile.TemporaryDirectory(prefix="pixelpocket-gallery-") as temp:
        for name, page, width, height, scale in PAGE_SHOTS:
            target = out_dir / name
            subprocess.run(
                [browser, "--headless", "--disable-gpu", "--hide-scrollbars",
                 "--disable-background-networking", f"--user-data-dir={Path(temp) / 'profile'}",
                 f"--window-size={width},{height}", f"--force-device-scale-factor={scale}",
                 f"--screenshot={target}", (ROOT / page).as_uri()],
                check=True, capture_output=True, timeout=60,
            )
            if not target.is_file() or target.stat().st_size == 0:
                raise ValueError(f"The browser wrote no screenshot for {page}")
            print(f"  {name:<26} <- {page} ({width}x{height} @{scale}x)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-pages", action="store_true",
                        help="only rebuild the round captures 01..03")
    args = parser.parse_args()
    GALLERY.mkdir(exist_ok=True)
    build_round(GALLERY)
    if not args.skip_pages:
        build_pages(GALLERY)
    return 0


if __name__ == "__main__":
    sys.exit(main())
