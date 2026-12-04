# Changelog

All notable changes to PIXELPOCKET COLOR on M5Stack StopWatch are documented in this file.

## [Unreleased]

### Project workflow

- Added lifecycle documents for requirements, planning, implementation,
  testing, development and release, along with repository PR guidance.
- Kept the generated icon header in LF format during Git checkout so Windows
  native QA can compare it byte for byte (BUG-46).
- Used .NET SHA-256 in native QA so the project verification command can compare
  screenshots when its Windows PowerShell subprocess lacks `Get-FileHash`
  (BUG-50).

## [2.0.0] - 2026-12-01

### Hardware, Power & Performance Architecture
- Added mandatory `M5IOE1` (`0x4F` / `0x6F` over `In_I2C(47, 48)`) panel rail bring-up (`gpio4`, `gpio5`, `gpio8`) before `M5.begin()` so cold battery boots always power the `468x468` CO5300 AMOLED panel cleanly.
- Eliminated duplicate LVGL ticks and duplicate `M5.update()` calls per frame; switched `LV_DEF_REFR_PERIOD` to `16` ms with `IRAM_ATTR` hot LVGL hooks (`include/esp32/lv_attr_esp32.h`) and `-O2` pixel-upscaling paths (`WATCH_HOT_FN`).
- Trimmed `LV_DRAW_SW_SUPPORT_*` codecs on ESP32 to `RGB565`, `RGB565A8`, and `A8`, converting all 10 portraits, 24 UI icons, and the procedural `128x128` pet sprite buffer to planar `LV_COLOR_FORMAT_RGB565A8`.
- Added 3-strike Safe Mode (`boot_strikes >= 3`), ELF coredump summary/erase support (`device_storage.*`), adaptive `80/240 MHz` CPU scaling, `45 ms` throttled BMI270 step/shake/tilt-wake IMU sampling, non-blocking multi-note 8-bit chiptunes + multi-pulse vibration trains (`hw_feedback.*`), and USB-safe `GPIO_NUM_1/2` battery light sleep (`device_power.*`).
- Added `app::DeviceConfig`, `app::LogRing`, `@JSON:` USB Web Serial telemetry & bench protocol (`device_serial.*`), and `[env:m5stack-stopwatch-bench]` (`STOPWATCH_BENCH=1` + `tools/bench_hw.py`).

### Visual, UX & Native QA Fixes
- Aligned panel geometry and assets cleanly to native `468x468` (`234x234` 2x sky/backdrop upscaler, cleaned `bg_title` nebula center, border flood-fill tight-cropped `48x48` transparent `RGB565A8` portraits).
- Added burn-in-safe `#000000` AMOLED Always-On Display mode with minute pixel-drift (`ui::set_aod` + simulator hotkey `O` + `08_aod_dim.png` golden check).
- Fixed Stage rim arc geometry (`142..218` deg left XP, `322..38` deg right Care filling bottom-up), chord-safe `256x46` pill HUD, non-overlapping `44x44` curved dock buttons, `StageRenderCache` zero-flush idle gating, dark contrast banners on `Evolution`, stretched `LV_IMAGE_ALIGN_STRETCH` icons/stars, `SleepToggle` toast polarity, and `toast()` un-hiding after expiry.
- Fixed Menus & Stats (`3x36` exact row list height, dark card backing behind XP/Trophy Dex, Coins row & live stats tick, visible Reset confirm modal, `More` parent navigation hierarchy, and full hardware `A/B/ALong` row cursor navigation).
- Fixed all 3 mini-games (`BerryCatch` local field coordinates, touch drag `LV_EVENT_PRESSING`, auto-catch collision, instant `A/B` arcade repeat without `ALong` exit conflict; `TimingStrike` `cos`/`sin` alignment & full-ring tap; `RetroMemory` hardware cursor highlight; centered Result `OK`).
- Added owner printable QRC & browser Web Serial hub (`quick-reference.html`).
