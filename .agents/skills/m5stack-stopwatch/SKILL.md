---
name: m5stack-stopwatch
description: Build, preview, flash, benchmark and inspect the M5Stack StopWatch (ESP32-S3R8) PIXELPOCKET COLOR app. Covers the 468x468 CO5300 round AMOLED, M5IOE1 panel rails, [env:native] SDL2 QA, [env:m5stack-stopwatch] / [env:m5stack-stopwatch-bench], Web Serial @JSON hub, and USB-C flashing.
---

# M5Stack StopWatch

Dual-target PlatformIO project for the **M5Stack StopWatch** (ESP32-S3R8, 16MB Flash,
8MB OPI PSRAM, **468x468** CO5300 round AMOLED `offset_x = 6`, M5IOE1 IO expander,
CST820B touch, ES8311 audio, BMI270 IMU, RX8130CE RTC, M5PM1 PMIC).

| Env | Target | Purpose |
| --- | --- | --- |
| `native` | PC (SDL2) | Instant preview of the exact 468x468 round UI |
| `m5stack-stopwatch` | ESP32-S3R8 | Production firmware (Arduino + M5Unified + M5GFX + LVGL v9) |
| `m5stack-stopwatch-bench` | ESP32-S3R8 | Microsecond `STOPWATCH_BENCH` profiling firmware for `tools/bench_hw.py` |

## Ground rules (non-negotiable)

- **OPI PSRAM is mandatory.** `board_build.arduino.memory_type = qio_opi` must stay in
  `platformio.ini`. Without it `M5GFX` fails silently and the panel stays black.
- **M5IOE1 panel power + M5Unified + M5GFX only.** Power `gpio4`/`gpio5`/`gpio8` via
  `M5IOE1_Class` (`0x4F`/`0x6F` on `In_I2C(47, 48)`) before `M5.begin()`. Never add
  standalone `M5PM1` or `M5IOE1` packages to `lib_deps`.
- **UI code lives in `src/ui/`** — pure LVGL v9 + plain state structs, zero ESP32 headers.
  Pure telemetry/app logic lives in `src/app/` and `src/game/`. Hardware drivers live in `src/hw/`.
- **Round-screen design.** 468x468 circular display: keep critical text and buttons
  inside the 330x330 inscribed safe zone (~69px corner padding), touch targets `>= 44 px`,
  and use curved `lv_arc` indicators along radius `~224 px`.
- **Safe power floor & USB-safe sleep.** Keep CPU clock `>= 80 MHz` (never `40 MHz`) and
  never enter `esp_light_sleep_start()` while USB VBUS (`>= 4000 mV`) is present or charging.

## PC preview & deterministic QA

```powershell
pio run -e native
.\.pio\build\native\program.exe    # P = screenshot, O = AOD dim preview, H = pet hug
.\tools\qa_native.ps1
```

After visually verifying all `qa_screenshots/*.png` frames after an intentional UI change:

```powershell
.\tools\qa_native.ps1 -UpdateReferences
```

## Device build, flash, and microsecond benchmark

```powershell
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch -t upload
pio device monitor -b 115200

# Benchmark loop / draw / LVGL / flush latency:
pio run -e m5stack-stopwatch-bench -t upload
python tools\bench_hw.py --port COM3 --label verified
pio run -e m5stack-stopwatch -t upload
```

### USB-C flash mode (StopWatch)

1. Plug in USB-C (data cable).
2. **Hold the StopWatch power button for ~2 seconds** until the internal **green LED** turns on, then release.
3. Run the upload command above.
