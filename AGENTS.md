# AGENTS.md — PIXELPOCKET COLOUR (M5Stack StopWatch)

Single canonical agent guide for this repository. `CLAUDE.md`, `GEMINI.md`
and `.github/copilot-instructions.md` are thin pointers to this file; never
duplicate rule text there. This project was adopted into the
[M5Stack StopWatch boilerplate](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate)
(lineage in `project-status.json`, contract in
[BOILERPLATE-UPGRADES.md](04.%20Documentation/BOILERPLATE-UPGRADES.md)).

## Project workflow

- Start with `python tools/project.py status` and `python tools/project.py doctor` — both automatically check online `origin/main`, upstream boilerplate releases and GitHub `in-work` locks (pull/rebase first if behind `origin/main`). Read the [requirements](00.%20Requirements/REQUIREMENTS.md), the active stage document and the [latest verification evidence](03.%20Testing/TESTING.md). Keep `project-status.json` current as the focus changes.
- Treat this file and [STRUCTURE-POLICY.md](04.%20Documentation/STRUCTURE-POLICY.md) as the source of truth. Keep the repository root tidy: no stray reports, duplicate plans, temp scripts, logs, backups or ad-hoc PNGs at root (enforced by `03. Testing/host/test_hygiene.py`).
- Start each change on a branch from the latest `origin/main` (`git config --local core.hooksPath .githooks` blocks direct pushes to `main` and pushes behind online `origin/main`), push only the work branch and merge through a pull request after verification. See [GIT-WORKFLOW.md](04.%20Documentation/GIT-WORKFLOW.md).
- For a debug session read the [issue register](03.%20Testing/BUG_REPORT.md) first. Update findings by ID with evidence and revision.
- Update requirements when user-visible behaviour changes; refer to the stable requirement IDs (`PPC-…`) in plans, tests and PRs.
- Use [stopwatch-project](.agents/skills/stopwatch-project/SKILL.md), [maintain-project-docs](.agents/skills/maintain-project-docs/SKILL.md), [boilerplate-upgrade](.agents/skills/boilerplate-upgrade/SKILL.md) and [boilerplate-contribute](.agents/skills/boilerplate-contribute/SKILL.md); the [skill inventory](04.%20Documentation/SKILLS.md) routes the rest. Keep `.agents/skills/` and `.github/skills/` byte-for-byte identical.
- Check `python tools/project.py lock --status` (and acquire `lock --owner "<agent>" --note "..." [--hardware] [--github]`) before modifying shared repos or flashing a physical C152 watch so simultaneous LLM sessions never collide; run `python tools/project.py unlock` when done.
- `README.md` opens with `04. Documentation/header-banner.png` (rendered with `python tools/make_gallery.py` from `tools/branding.json`, the quick-reference logo and the real home-screen capture; `render_branding.py` is the generic boilerplate renderer and is not used for this banner). The 6-shot `qa_screenshots/` gallery is rebuilt with `python tools/make_gallery.py` from the simulator references; keep the `tools/branding.json` version, README release badge and top `CHANGELOG.md` heading identical.
- Check the boilerplate version with `python tools/project.py version`; apply upstream changes with `python tools/project.py upgrade --check / --plan / --apply` (and promote reusable StopWatch findings upstream via `boilerplate-contribute`). `tools/project.py` reads this project's `verification` and custom layout keys from `project-status.json` natively without a fork.
- Run `python tools/project.py verify --native-only` for shared-logic changes and `python tools/project.py verify` before a firmware handoff; run `python tools/security_audit.py` before committing. Record flash, USB, touch, battery and peripheral evidence only when observed on the physical watch.
- Update `README.md`, `CHANGELOG.md` and matching docs/skills in the same change as behaviour. Keep secrets, simulator saves and build output out of Git.

## Target hardware

M5Stack **StopWatch C152** (round sports watch):

| Component | Detail |
|---|---|
| MCU | ESP32-S3R8 (dual-core Xtensa LX7 @ 80 / 240 MHz) |
| Flash | 16 MB |
| PSRAM | 8 MB **OPI** (Octal) |
| Display | **468 × 468** round AMOLED, CO5300 controller (`offset_x = 6`) |
| IO Expander | M5IOE1 (`0x4F` / `0x6F` over `In_I2C(47, 48)`, `gpio4`/`5`/`8` panel rails) |
| Touch | CST820B (I²C capacitive) |
| Audio | ES8311 codec + I²S speaker/mic |
| IMU | BMI270 (6-axis, polled at `45 ms`) |
| PMIC / RTC | M5PM1 / RX8130CE |

## Hard rules

### 1. OPI PSRAM is mandatory

```ini
board_build.arduino.memory_type = qio_opi
```

Without this flag the ESP32-S3 boots with quad-SPI PSRAM timings, `M5GFX` silently
fails to allocate/init the AMOLED panel, and the **screen stays completely black**
with no error in the serial log. Never remove this flag from
`[env:m5stack-stopwatch]`.

### 2. M5IOE1 panel rails + `M5Unified` + `M5GFX` only

- Power the display panel rails (`gpio4`, `gpio5`, `gpio8` via `M5IOE1_Class` on
  `In_I2C(47, 48)`) **before** calling `M5.begin()`, otherwise cold battery boots
  stay dark.
- Never add the standalone `M5PM1` or `M5IOE1` libraries to `lib_deps`. Those packages
  redefine symbols already provided by `M5Unified` and trigger duplicate-symbol link errors.
- Keep CPU floor at `>= 80 MHz` (never `40 MHz`) and never call `esp_light_sleep_start()`
  when USB VBUS (`>= 4000 mV`) is present, charging, or unreadable.

### 3. Strict code separation

All firmware lives under `02. Implementation/firmware/`:

```
02. Implementation/firmware/
├── src/
│   ├── app/     ← WatchApp lifecycle, DeviceConfig JSON, 24-entry LogRing (zero hardware/LVGL)
│   ├── game/    ← pure C++ Tamagotchi engine, species, procedural sprite, minigames
│   ├── ui/      ← pure LVGL v9 + plain C++ structs. ZERO ESP32/Arduino headers.
│   ├── hw/      ← M5Unified/M5IOE1/M5PM1/BMI270/RX8130CE/WebSerial drivers & SDL2 native HAL
│   ├── assets/  ← generated by tools/build_assets.py (never hand-edit)
│   └── main_native.cpp / main_esp32.cpp
├── include/     ← lv_conf.h per target (native/, esp32/) and perf_bench.h
└── assets/raw/  ← source images and audio for tools/build_assets.py
```

* `src/app/**` and `src/game/**` are pure C++ (no LVGL, ESP32, Arduino, or SDL2).
* `src/ui/**` must compile cleanly on the PC (`[env:native]`, SDL2). It may **not**
  include `<Arduino.h>`, `<M5Unified.h>`, `<esp_heap_caps.h>`, or any other ESP32
  header, and may not call `delay()`/`millis()` — use LVGL timers, callbacks, and state structs.
* Images, portraits, icons, and the `128x128` pet sprite use **`RGB565`** / planar
  **`RGB565A8`** so LVGL software draw codecs stay trimmed (`RGB565`, `RGB565A8`, `A8`).

### 4. Design for a 468 × 468 circular display

* Physical CO5300 resolution is **468 × 468** (inscribed safe zone **330 × 330 px**,
  **69 px** corner padding). Keep critical widgets inside the circular chord.
* Outer rim arcs (`460 × 460`, radius `~224 px`) hug the left (`142..218 deg` XP) and
  right (`322..38 deg` Care) bezel without crossing the top pill HUD (`256 × 46`) or
  the curved bottom `44 × 44` action dock.
* Burn-in-safe `#000000` AMOLED Always-On Display activates after idle timeout and
  dims/shifts clock coordinates subtly on minute rollover.

### 5. Always build and QA the PC simulator first

```powershell
pio run -e native                              # build the SDL2 simulator
.pio\build\native\program.exe                  # launch the 468x468 circular preview (O toggles AOD)
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1
```

The native build takes SDL2 flags from `pkg-config` (MSYS2 UCRT64 on Windows,
`libsdl2-dev` on Linux CI).

### 6. USB-C flashing procedure & benchmarking

1. Plug in the USB-C data cable.
2. If the upload does not start on its own, **hold the power button for ~2 seconds**
   until the internal **green LED turns on**, release it (download mode) and retry.
3. Run `pio run -e m5stack-stopwatch -t upload`.

For microsecond profiling on physical hardware:

```powershell
pio run -e m5stack-stopwatch-bench -t upload
python tools\bench_hw.py --port COM3 --label post_opt
pio run -e m5stack-stopwatch -t upload          # re-flash clean production build afterwards
```

## Layout constants

```cpp
static constexpr lv_coord_t kScreenSize  = 468;   // full CO5300 AMOLED resolution
static constexpr lv_coord_t kSafeZone    = 330;   // inscribed square inside the circle
static constexpr lv_coord_t kCornerPad   = 69;    // (468 - 330) / 2
static constexpr lv_coord_t kRimRadius   = 224;   // outer rim arc radius
```

## Useful commands

```powershell
python tools/project.py verify --native-only
python tools/project.py verify
pio run -e native
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1 -UpdateReferences
python tools\build_assets.py            # add --check to verify only
python tools\build_icons.py --check
python tools\make_gallery.py
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch-bench
pio device monitor -e m5stack-stopwatch
```

## Boilerplate Documentation & Release Gates

- Follow [`04. Documentation/WRITING-GUIDE.md`](04.%20Documentation/WRITING-GUIDE.md), [`VISUAL-GUIDE.md`](04.%20Documentation/VISUAL-GUIDE.md), and [`GLOSSARY.md`](04.%20Documentation/GLOSSARY.md); run `python tools/check_documentation.py` (blocking) and `--advisory` before commits.
- Describe PR changes under `## [Unreleased]` in `CHANGELOG.md`; never manually bump versions or push tags in PRs (`auto-release.yml` publishes on merge and `verify.yml` enforces `auto_release.py guard`).

## Screen guide and artwork (VIS-001)

Use [stopwatch-screen-map](.agents/skills/stopwatch-screen-map/SKILL.md) and [stopwatch-visual-audit](.agents/skills/stopwatch-visual-audit/SKILL.md).
Follow the configured paths in project-status.json. The release hook uses `tools/check_visuals.py --render-banner` for this app.

**Warning.** Regeneration overwrites tracked assets. Use `python tools/make_gallery.py` for the gallery and habitat artwork. Run the visual generator last.

Run `python tools/check_visuals.py` and `python tools/check_owner_card.py --responsive` before handoff. Keep the README guide and QRC generated from one source.
