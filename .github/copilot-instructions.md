# Copilot Instructions — M5Stack StopWatch Firmware

> Cross-agent mirror of [`AGENTS.md`](../AGENTS.md).
> Both files must be kept in sync. The `.github/copilot-instructions.md` copy is the
> one auto-loaded by GitHub Copilot Chat; [`AGENTS.md`](../AGENTS.md) serves Claude Code,
> Codex, Cursor and any other agent that reads `AGENTS.md` from the repository root.

## Project documentation

Start project work with `python tools/project.py status`. Read the
[requirements](../00.%20Requirements/REQUIREMENTS.md), the active stage document,
and the [latest verification evidence](../03.%20Testing/TESTING.md). Keep
`project-status.json` current. For debug work, start with the
[issue register](../03.%20Testing/BUG_REPORT.md) and record findings by ID.
Use the [skill inventory](../04.%20Documentation/SKILLS.md) for local procedures
and the [release checklist](../05.%20Go-Live/RELEASE.md) for firmware handoff.

See [README.md](../README.md) for the quick start, [docs/README.md](../docs/README.md)
for product documentation, and [quick-reference.html](../quick-reference.html)
for the owner controls and USB Web Serial setup hub.

## Target hardware

M5Stack **StopWatch** (round sports watch):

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
  when USB VBUS (`>= 4000 mV`) is present or charging.

### 3. Strict code separation

```
src/
├── app/           ← WatchApp lifecycle, DeviceConfig JSON, 24-entry LogRing (zero hardware/LVGL)
├── game/          ← pure C++ Tamagotchi engine, species, procedural sprite, minigames
├── ui/            ← pure LVGL v9 + plain C++ structs. ZERO ESP32/Arduino headers.
├── hw/            ← M5Unified/M5IOE1/M5PM1/BMI270/RX8130CE/WebSerial drivers & SDL2 native HAL
└── main_native.cpp / main_esp32.cpp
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

### 6. USB-C flashing procedure & benchmarking

1. Plug in the USB-C data cable.
2. **Hold the power button for ~2 seconds** until the internal **green LED turns on**.
3. Release the button — the chip is now in download mode.
4. Run `pio run -e m5stack-stopwatch -t upload`.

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
pio run -e native
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1
powershell -ExecutionPolicy Bypass -File tools\qa_native.ps1 -UpdateReferences
python tools\build_assets.py
python tools\build_icons.py --check
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch-bench
pio device monitor -e m5stack-stopwatch
```
