<p align="center">
  <img src="04.%20Documentation/header-banner.png" alt="PIXELPOCKET COLOUR — Retro 8-Bit Virtual Pet for the M5Stack StopWatch C152" width="100%">
</p>

<h1 align="center">PIXELPOCKET COLOUR</h1>

<p align="center">
  An LVGL 9.6 retro colour <strong>virtual pet</strong> for the <strong>M5Stack StopWatch C152 (ESP32-S3R8 · 468×468 round AMOLED)</strong>: ten hatchable species with branching evolutions, three round mini-games, step-powered care, a burn-in-safe Always-On Display, a USB Web Serial setup companion, and an SDL2 PC simulator with pixel-exact QA.
</p>

<p align="center">
  <a href="https://github.com/LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor/releases/tag/v2.3.1"><img src="https://img.shields.io/badge/release-v2.3.1-f0c53c?style=for-the-badge" alt="Release v2.3.1"></a>
  <a href="https://github.com/LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor/actions/workflows/verify.yml"><img src="https://img.shields.io/github/actions/workflow/status/LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor/verify.yml?branch=main&label=CI%20verify&style=for-the-badge" alt="CI Verify Status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-38bdf8?style=for-the-badge" alt="MIT License"></a>
  <img src="https://img.shields.io/badge/hardware-M5Stack%20StopWatch%20(ESP32--S3)-0f1b2e?style=for-the-badge" alt="M5Stack StopWatch ESP32-S3">
  <img src="https://img.shields.io/badge/UI-LVGL%209.6-137f8e?style=for-the-badge" alt="LVGL 9.6">
  <img src="https://img.shields.io/badge/build-PlatformIO-4ade80?style=for-the-badge" alt="PlatformIO">
</p>

<p align="center">
  <a href="#visual-preview">Visual Preview</a> ·
  <a href="#highlights">Highlights</a> ·
  <a href="#controls--navigation">Controls</a> ·
  <a href="#quick-start">Quick Start</a> ·
  <a href="#project-map">Project Map</a> ·
  <a href="#boilerplate-lineage">Boilerplate Lineage</a>
</p>

---

<!-- screen-map:start -->
## Screen Elements Map

<p align="center">
  <img src="04.%20Documentation/screen-elements-map.png" width="100%" alt="PixelPocket Colour · Day habitat with numbered features listed below">
</p>

<details>
<summary>Read the numbered screen guide</summary>

1. **Pet identity** — Check the name and current form in the top panel.
2. **Experience** — The left rim tracks progress toward the next level.
3. **Pet interaction** — Tap your pet for affection. Hold for a big hug.
4. **Care actions** — Use the curved dock to feed, clean, play, heal or put your pet to sleep.
5. **Level and status** — Read level, clock, coin balance and battery at the top.
6. **Care score** — The right rim tracks care. Care influences how the pet evolves.
7. **Vital signs** — The four meters show hunger, happiness, energy and hygiene.
8. **More options** — Tap the three dots for the shop, wardrobe, stats and settings.

On the habitat screen, press A for More or B for a favorite treat. In menus, A moves the highlight and B selects.

</details>
<!-- screen-map:end -->

## Visual Preview

Round captures come from the deterministic simulator references in
[`03. Testing/visual-references/`](03.%20Testing/visual-references/) (rebuilt with
`python tools/make_gallery.py`); the owner pages are captured in headless Chrome/Edge.

| Home Habitat (`468×468` Round RGBA) | Berry Catch Mini-Game | Always-On Display |
| :---: | :---: | :---: |
| <img src="qa_screenshots/01_watch_idle.png" width="210" alt="Day habitat stage"> | <img src="qa_screenshots/02_watch_running.png" width="210" alt="Berry Catch mini-game"> | <img src="qa_screenshots/03_watch_paused.png" width="210" alt="Burn-in-safe Always-On Display"> |
| **STAGE**: pet dome, XP (left) and care (right) rim arcs, vital pills and curved action dock. | **PLAY**: catch berries, dodge skulls; A / B or drag to move, A + B to leave. | **AOD**: pure `#000000` clock that drifts every minute to protect the AMOLED. |

| Printable Quick Reference (`1120×850`) | Setup Companion · Mobile (`390×844`) | Setup Companion · Desktop (`1280×800`) |
| :---: | :---: | :---: |
| <img src="qa_screenshots/04_quick_reference.png" width="260" alt="Printable owner quick reference"> | <img src="qa_screenshots/05_companion_mobile.png" width="165" alt="Mobile setup companion"> | <img src="qa_screenshots/06_companion_desktop.png" width="260" alt="Desktop setup companion"> |
| **OWNER CARD**: offline dial map, controls, species table and USB notes. | **MOBILE COMPANION**: clock sync, timers and live telemetry. | **DESKTOP COMPANION**: Web Serial setup, care actions and the device log ring. |

---

## Highlights

- **Designed for the 468×468 circular CO5300 AMOLED**: cosmic title portal, translucent pet habitat dome (`160×160` crisp 5× pixel sprite), curved top HUD pill, XP (left) and Care Score (right) rim arcs, curved bottom dock, circular Memory pods, rounded Berry Catch arena, and a burn-in-safe Always-On Display.
- **10 companions** (`Pyrobit`, `Aquapup`, `Leafkin`, `Voltkit`, `Ghosted`, `Mechapod`, `Starling`, `Slimey`, `Draclet`, `Pebblex`), each with a passive perk, Heroic / Chaotic Lv.15 branches and a Lv.100 Legend form.
- **3 mini-games** (`Berry Catch`, `Timing Strike`, `Retro Memory`) with high scores, XP and coins for the Shop.
- **Watch integrations**: BMI270 step counting, shake-to-clean and raise-to-wake; ES8311 voice clips and chiptunes; RX8130CE RTC; M5IOE1 panel rails and haptics; M5PM1 power telemetry; two-slot NVS saves with CRC and backup recovery; 3-strike Safe Mode and core-dump reporting.
- **Portable architecture**: game (`game/`), app model (`app/`) and LVGL UI (`ui/`) compile unchanged for the ESP32-S3 and the SDL2 simulator (`[env:native]`).

---

## Controls & Navigation

| Input | Stage | Menus | Mini-Games |
|---|---|---|---|
| **Left button (`BtnA`, GPIO 2)** | Tap: open **More** | Tap: next row / page | Berry Catch: left · Memory: next pod |
| **Right button (`BtnB`, GPIO 1)** | Press: favourite treat | Press: pick / toggle | Berry Catch: right · Timing: strike · Memory: tap pad |
| **Back** | — | **Hold A (~0.4 s)** | Hold A, hold B, **A + B** (Berry Catch) or the top-left **&lt;** |
| **Touch (`CST820`)** | Tap pet (love), hold pet (hug), tap the dock | Tap rows, `<` back, brightness slider | Drag the arena, tap to strike, tap pods |
| **Motion (`BMI270`)** | Walk to hatch and earn coins; shake to clean | — | — |

The first press while the screen is dimmed or asleep only wakes the watch.

---

## Quick Start

```powershell
# Repository health, skill parity, security audit and host tests
python tools/project.py doctor
python tools/security_audit.py
python -B -m unittest discover -s "03. Testing/host"

# Simulator: build, run (O toggles AOD, H hugs) and full native QA
pio run -e native
.\.pio\build\native\program.exe
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1

# Everything above plus the ESP32-S3 production and bench builds
python tools/project.py verify
```

> [!IMPORTANT]
> Keep `board_build.arduino.memory_type = qio_opi` in `[env:m5stack-stopwatch]`. The StopWatch uses 8 MB OPI PSRAM; quad-SPI timings leave the AMOLED black.

Flash the watch over USB-C (if the upload does not start, hold the power button ~2 s until the green LED lights, release, retry):

```powershell
pio run -e m5stack-stopwatch -t upload
```

Then open [`companion/index.html`](companion/index.html) in desktop Chrome or Edge to sync the clock and adjust timers. The [user manual](04.%20Documentation/USER_MANUAL.md) covers play and setup; [DEVELOPMENT.md](04.%20Documentation/DEVELOPMENT.md) covers toolchains, assets and profiling; [TESTING.md](03.%20Testing/TESTING.md) holds the evidence.

---

## Project Map

| Path | Responsibility |
|---|---|
| [`02. Implementation/firmware/src/app/`](02.%20Implementation/firmware/src/app/) | `DeviceConfig` JSON schema, payload framing check, 24-entry `LogRing` |
| [`02. Implementation/firmware/src/game/`](02.%20Implementation/firmware/src/game/) | Pure C++ pet simulation, species, procedural sprite, mini-games, CRC save codec |
| [`02. Implementation/firmware/src/ui/`](02.%20Implementation/firmware/src/ui/) | LVGL 9.6 round screens, sprite scaler, AOD, icons |
| [`02. Implementation/firmware/src/hw/`](02.%20Implementation/firmware/src/hw/) | SDL2 HAL (`hw_native`) and M5Unified / M5IOE1 / BMI270 / RX8130CE / Web Serial (`hw_esp32`, `device_*`) |
| [`02. Implementation/firmware/assets/raw/`](02.%20Implementation/firmware/assets/raw/) | Source images and audio for `tools/build_assets.py` |
| [`03. Testing/`](03.%20Testing/) | Evidence, issue register, visual references and boilerplate host tests |
| [`companion/index.html`](companion/index.html) | USB Web Serial setup companion |
| [`quick-reference.html`](quick-reference.html) | Printable owner quick reference |
| [`tools/`](tools/) | Boilerplate tooling plus `build_assets.py`, `build_icons.py`, `qa_native.ps1`, `make_gallery.py`, `bench_hw.py` |

Lifecycle documents: [requirements](00.%20Requirements/REQUIREMENTS.md) · [plan](01.%20Planning/PLAN.md) · [architecture](02.%20Implementation/README.md) and [modules](02.%20Implementation/MODULES.md) · [testing](03.%20Testing/TESTING.md) and [issues](03.%20Testing/BUG_REPORT.md) · [development](04.%20Documentation/DEVELOPMENT.md) · [release](05.%20Go-Live/RELEASE.md).

---

## Boilerplate Lineage

This project was adopted into the
[M5Stack StopWatch boilerplate](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate)
at **v1.2.0** (recorded in `project-status.json`). Check for upstream releases with
`python tools/project.py version` and follow
[BOILERPLATE-UPGRADES.md](04.%20Documentation/BOILERPLATE-UPGRADES.md) to apply them.
Its `tools/project.py` carries a marked derived-project extension so `verify` runs
this project's own checks instead of the template timer firmware.

## Versioning & Releases

Releases follow [Semantic Versioning](https://semver.org/); see [CHANGELOG.md](CHANGELOG.md)
and the [release checklist](05.%20Go-Live/RELEASE.md). Licensed under the [MIT License](LICENSE).
