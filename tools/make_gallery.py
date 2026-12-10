"""Build the README imagery: header banner and 6-shot gallery.

The banner (04. Documentation/header-banner.png, 2240x720) is composed from
the same assets as the owner card's header: the project logo
(04. Documentation/logo.svg), the card's colours, the pills and version from
tools/branding.json, and the real home-screen capture (01_watch_idle.png).
The boilerplate's tools/render_branding.py draws a generic template banner
instead, so do not use it here.

The gallery lives in qa_screenshots/.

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

    python tools/make_gallery.py                 # banner + gallery
    python tools/make_gallery.py --banner-only
"""
from __future__ import annotations

import argparse
import html
import json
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
DOCS = ROOT / "04. Documentation"
BANNER = DOCS / "header-banner.png"
BRANDING = TOOLS / "branding.json"
SIZE = 468
BANNER_CSS = (1120, 360)  # rendered at 2x -> 2240x720
BANNER_RADIUS = 28        # CSS px; the corners are made transparent
PILL_TONES = {"sky": "#22d3ee", "teal": "#2dd4bf", "mint": "#3dd97e", "gold": "#ffc53d",
              "pink": "#f778ba", "red": "#f25f5c"}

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


def banner_html(cfg: dict) -> str:
    logo = (DOCS / "logo.svg").as_uri()
    dial = (GALLERY / "01_watch_idle.png").as_uri()
    pills = "".join(
        f'<span class="pill" style="--tone:{PILL_TONES.get(p.get("tone"), "#22d3ee")}">'
        f'{html.escape(str(p.get("label", "")))}</span>'
        for p in cfg.get("pills", []))
    subtitle = html.escape(str(cfg.get("subtitle", "")))
    width, height = BANNER_CSS
    return f"""<!DOCTYPE html><html><head><meta charset="utf-8"><style>
  html, body {{ margin: 0; width: {width}px; height: {height}px; overflow: hidden; background: #070b16; }}
  .card {{
    position: relative; box-sizing: border-box; width: {width}px; height: {height}px;
    border-radius: {BANNER_RADIUS}px; border: 2px solid #2b3e72; overflow: hidden;
    background:
      radial-gradient(circle at 84% 50%, rgba(34, 211, 238, 0.20) 0%, rgba(61, 217, 126, 0.08) 26%, transparent 46%),
      radial-gradient(circle at 10% 0%, rgba(247, 120, 186, 0.10) 0%, transparent 40%),
      linear-gradient(135deg, #0d1328 0%, #141e3d 65%, #19264e 100%);
    font-family: "Segoe UI", system-ui, sans-serif; color: #eef4ff;
  }}
  .grid {{ position: absolute; inset: 0; opacity: 0.35;
    background-image: linear-gradient(rgba(255,255,255,0.035) 1px, transparent 1px),
                      linear-gradient(90deg, rgba(255,255,255,0.035) 1px, transparent 1px);
    background-size: 16px 16px; }}
  .left {{ position: absolute; left: 44px; top: 40px; width: 700px; }}
  .logo {{ display: block; width: 640px; height: auto; margin-left: -8px;
           filter: drop-shadow(0 14px 26px rgba(3, 6, 18, 0.55)); }}
  .subtitle {{ margin: 18px 0 0; font-size: 23px; font-weight: 700; color: #ffffff; }}
  .pills {{ display: flex; flex-wrap: wrap; gap: 8px; margin-top: 18px; }}
  .pill {{ font-size: 13px; font-weight: 700; padding: 6px 13px; border-radius: 999px;
           color: var(--tone); background: #0b1124;
           border: 1px solid color-mix(in srgb, var(--tone) 45%, #0b1124); }}
  .watch {{ position: absolute; right: 70px; top: 26px; width: 308px; height: 308px; }}
  .bezel {{ position: absolute; inset: 0; border-radius: 50%;
            background: radial-gradient(circle, #1a2446 62%, #0b1022 70%);
            border: 3px solid #2f4a86;
            box-shadow: 0 0 0 6px rgba(34, 211, 238, 0.12), 0 22px 44px rgba(3, 6, 18, 0.65); }}
  .face {{ position: absolute; left: 14px; top: 14px; width: 280px; height: 280px; border-radius: 50%; }}
  .btn {{ position: absolute; top: 118px; width: 12px; height: 72px; border-radius: 6px; }}
  .btn.a {{ left: -14px; background: #22d3ee; }}
  .btn.b {{ right: -14px; background: #ffc53d; }}
  .dot {{ position: absolute; width: 10px; height: 10px; border-radius: 2px; }}
</style></head><body><div class="card"><div class="grid"></div>
  <div class="left">
    <img class="logo" src="{logo}" alt="">
    <p class="subtitle">{subtitle}</p>
    <div class="pills">{pills}</div>
  </div>
  <div class="watch">
    <span class="btn a"></span><span class="btn b"></span>
    <div class="bezel"></div><img class="face" src="{dial}" alt="">
  </div>
  <span class="dot" style="left:770px;top:58px;background:#ffc53d"></span>
  <span class="dot" style="left:752px;top:84px;width:7px;height:7px;background:#f778ba"></span>
  <span class="dot" style="left:1088px;top:316px;background:#22d3ee"></span>
  <span class="dot" style="left:742px;top:300px;width:7px;height:7px;background:#3dd97e"></span>
</div></body></html>"""


def build_banner() -> None:
    cfg = json.loads(BRANDING.read_text(encoding="utf-8"))
    width, height = BANNER_CSS
    browser = browser_path()
    with tempfile.TemporaryDirectory(prefix="pixelpocket-banner-") as temp:
        page = Path(temp) / "banner.html"
        page.write_text(banner_html(cfg), encoding="utf-8")
        shot = Path(temp) / "banner.png"
        subprocess.run(
            [browser, "--headless", "--disable-gpu", "--hide-scrollbars",
             "--disable-background-networking", "--allow-file-access-from-files",
             f"--user-data-dir={Path(temp) / 'profile'}",
             f"--window-size={width},{height}", "--force-device-scale-factor=2",
             f"--screenshot={shot}", page.as_uri()],
            check=True, capture_output=True, timeout=60,
        )
        img = Image.open(shot).convert("RGBA")
    if img.size != (width * 2, height * 2):
        raise ValueError(f"The banner rendered at {img.size}, expected {width * 2}x{height * 2}")
    # Transparent rounded corners so the card sits cleanly on light and dark pages.
    scale = 4
    big = Image.new("L", (img.width * scale, img.height * scale), 0)
    radius = BANNER_RADIUS * 2 * scale
    ImageDraw.Draw(big).rounded_rectangle((0, 0, big.width - 1, big.height - 1), radius, fill=255)
    img.putalpha(big.resize(img.size, Image.LANCZOS))
    img.save(BANNER, optimize=True)
    print(f"  {BANNER.relative_to(ROOT).as_posix():<26} <- logo.svg + 01_watch_idle.png ({img.width}x{img.height})")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-pages", action="store_true",
                        help="skip the browser captures 04..06")
    parser.add_argument("--banner-only", action="store_true",
                        help="only rebuild 04. Documentation/header-banner.png")
    args = parser.parse_args()
    GALLERY.mkdir(exist_ok=True)
    if not args.banner_only:
        build_round(GALLERY)
        if not args.skip_pages:
            build_pages(GALLERY)
    build_banner()
    return 0


if __name__ == "__main__":
    sys.exit(main())
