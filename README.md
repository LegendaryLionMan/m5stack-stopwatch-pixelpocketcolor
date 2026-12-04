<p align="center">
  <img src="assets/logo.svg" width="760" alt="PIXELPOCKET COLOUR logo" />
</p>

<h1 align="center">PIXELPOCKET COLOUR</h1>

<p align="center">
  <strong>An LVGL v9 retro colour virtual-pet firmware for the M5Stack StopWatch (468&times;468 round AMOLED) with a cycle-accurate SDL2 PC simulator.</strong>
</p>

<p align="center">
  <img alt="Target" src="https://img.shields.io/badge/M5Stack-StopWatch-22D3EE?style=for-the-badge" />
  <img alt="MCU" src="https://img.shields.io/badge/ESP32--S3R8-8MB%20OPI%20PSRAM-FFC53D?style=for-the-badge" />
  <img alt="UI" src="https://img.shields.io/badge/LVGL-v9.6%20(468%C3%97468%20AMOLED)-3DD97E?style=for-the-badge" />
  <img alt="Simulator" src="https://img.shields.io/badge/Simulator-SDL2%20Native%20QA-F778BA?style=for-the-badge" />
</p>

---

## Screenshots

| Title &amp; Egg Selector | Day Habitat Stage | Minigame (Berry Catch) |
| :---: | :---: | :---: |
| <img src="qa_screenshots/01_title_eggs.png" width="230" alt="Title egg carousel" /> | <img src="qa_screenshots/02_stage_day.png" width="230" alt="Day stage UI" /> | <img src="qa_screenshots/04_minigame.png" width="230" alt="Berry Catch mini-game" /> |

| Stats &amp; Circular Trophy Dex | Lv.100 Legend Evolution | Interactive Big Hug &amp; AOD |
| :---: | :---: | :---: |
| <img src="qa_screenshots/06_stats_dex.png" width="230" alt="Stats and circular trophy dex" /> | <img src="qa_screenshots/05_evolution_lv100.png" width="230" alt="Legend evolution cinematic" /> | <img src="qa_screenshots/07_pet_hug.png" width="230" alt="Big hug interaction" /> |

---

## Highlights

- **Designed for the 468&times;468 circular CO5300 AMOLED screen**: circular cosmic title portal, translucent pet habitat dome (`160&times;160` crisp 5&times; pixel sprite), curved top HUD pill, outer XP (left cyan) &amp; Care Score (right green) rim arcs, curved `52&times;52` bottom radial dock, circular Memory pods, rounded Berry Catch arena, and a burn-in-safe `#000000` Always-On Display clock.
- **10 unique PixelPocket companions** (`Pyrobit`, `Aquapup`, `Leafkin`, `Voltkit`, `Ghosted`, `Mechapod`, `Starling`, `Slimey`, `Draclet`, `Pebblex`) — each with branching Heroic / Chaotic Lv.15 evolutions and unique Lv.100 Legend forms.
- **3 playable mini-games** (`Berry Catch`, `Pixel Timing Strike`, `Retro Memory`) with persistent high scores, XP, and coins.
- **Hardware watch integrations**: 6-axis IMU step counting &amp; shake-to-clean (`BMI270`), ES8311 I&sup2;S voice clips &amp; chiptune SFX, hardware RTC (`RX8130CE`) time sync, M5IOE1 panel rails, M5PM1 power management, and a browser USB Web Serial configuration &amp; telemetry hub in [quick-reference.html](quick-reference.html).
- **Strict portable architecture**: game logic (`src/game`), app lifecycle (`src/app`), and LVGL UI (`src/ui`) compile cleanly on both ESP32-S3 and the Windows/SDL2 simulator (`[env:native]`).

---

## Controls &amp; Navigation

| Input | Stage | Menus (`Feed` / `Play` / `Stats` / `Settings`) | Mini-Games |
|---|---|---|---|
| **Left Button (`BtnA` · GPIO 2)** | Press: Open **More** | Press: Next row / Page Stats | Berry Catch: Left (`Hold` moves) &bull; Memory: Next pod |
| **Right Button (`BtnB` · GPIO 1)** | Press: Favorite Treat | Press: Pick / Toggle row | Berry Catch: Right &bull; Timing: Strike &bull; Memory: Tap pad |
| **Exit / Back Gesture** | Hold A: Cycle wake / Back | **Hold A**: Go back | **Hold A**, **Hold B**, **A + B** (Berry Catch), or top-left **&lt;** button |
| **Touchscreen (`CST820`)** | Tap pet (love), Hold pet (hug), Tap `52&times;52` dock | Tap pill rows, `<` Back button, brightness slider | Drag Berry arena, tap below HUD to Strike, tap Memory pods |
| **IMU Motion (`BMI270`)** | Walk to hatch &amp; earn coins; Shake wrist to clean mess | &mdash; | &mdash; |

---

## Get Started

### Requirements

- [PlatformIO Core](https://platformio.org/)
- Python 3 (plus Pillow for regenerating assets / screenshots and PySerial for hardware benchmarks)
- SDL2 development libraries matching the paths in [`platformio.ini`](platformio.ini)

### Build, Simulate &amp; Run Automated QA

```powershell
pio run -e native                              # Build the Windows SDL2 simulator
.\.pio\build\native\program.exe                # Launch interactive 468x468 circular preview ('O' toggles AOD)
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1
```

### Build &amp; Flash the M5Stack StopWatch

> **Hard requirement**: Keep `board_build.arduino.memory_type = qio_opi` in `[env:m5stack-stopwatch]` inside [`platformio.ini`](platformio.ini). The StopWatch uses 8 MB OPI (Octal) PSRAM; quad-SPI timings will leave the AMOLED screen black.

1. Plug the M5Stack StopWatch into USB-C.
2. **Hold the power button for ~2 seconds** until the internal **green LED turns on**, then release to enter download mode.
3. Build and upload firmware:

```powershell
pio run -e m5stack-stopwatch -t upload
```

See [quick-reference.html](quick-reference.html) for the printable QRC and Chrome/Edge Web USB Serial clock-sync hub, and [`.github/skills/m5stack-stopwatch/SKILL.md`](.github/skills/m5stack-stopwatch/SKILL.md) for flashing &amp; hardware benchmark workflows (`tools\bench_hw.py`).

---

## Project Map

| Path | Responsibility |
|---|---|
| [`assets/logo.svg`](assets/logo.svg), [`assets/logo.png`](assets/logo.png) | **PIXELPOCKET COLOUR** vector &amp; high-resolution raster logo assets |
| [`src/app/`](src/app/) | Platform-independent `WatchApp` lifecycle, JSON config schema, 24-entry `LogRing` |
| [`src/game/`](src/game/) | Pure C++ pet simulation, species database, procedural sprites, mini-games, CRC save codec |
| [`src/ui/`](src/ui/) | Pure LVGL v9 (`468&times;468`) circular screens, `160&times;160` 5&times; sprite scaler, burn-in-safe AOD, icons |
| [`src/hw/`](src/hw/) | SDL2 HAL (`hw_native`) and M5Unified / M5IOE1 / BMI270 / RX8130CE / Web Serial (`hw_esp32`) |
| [`src/assets/`](src/assets/) | Generated `RGB565` / `RGB565A8` backgrounds, portraits, and compressed ES8311 voice clips |
| [`tools/`](tools/) | [`build_assets.py`](tools/build_assets.py), [`build_icons.py`](tools/build_icons.py), [`qa_native.ps1`](tools/qa_native.ps1), [`bench_hw.py`](tools/bench_hw.py) |
| [`qa_screenshots/`](qa_screenshots/) | Deterministic 8-shot 468&times;468 QA screenshot references |
| [`quick-reference.html`](quick-reference.html) | Printable Owner Quick Reference Card + Web Serial clock sync &amp; live telemetry hub |
| [`docs/`](docs/) | Architecture notes, development guide, and new-project template docs |

---

## Documentation

- [Requirements and acceptance IDs](00.%20Requirements/REQUIREMENTS.md)
- [Implementation plan and remaining work](01.%20Planning/PLAN.md)
- [Module inventory](02.%20Implementation/MODULES.md)
- [Verification and issue tracking](03.%20Testing/TESTING.md)
- [Project development and skills](04.%20Documentation/DEVELOPMENT.md)
- [Release checklist](05.%20Go-Live/RELEASE.md)
- [Documentation index](docs/README.md)
- [Architecture and module boundaries](docs/ARCHITECTURE.md)
- [Development and QA workflow](docs/DEVELOPMENT.md)
- [Reuse this as a new-project template](docs/NEW_PROJECT_TEMPLATE.md)
