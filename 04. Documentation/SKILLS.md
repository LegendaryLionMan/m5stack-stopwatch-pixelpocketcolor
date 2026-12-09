# StopWatch skill inventory

Skills under `.agents/skills/` travel with the boilerplate and are mirrored byte-for-byte under `.github/skills/`. Each skill links to the source of truth for the active app.

| Template skill | Origin | Reusable scope |
|---|---|---|
| [stopwatch-project](../.agents/skills/stopwatch-project/SKILL.md) | Written for this boilerplate. | Project kickoff (`init`/`new`), stage handoff, requirements, test evidence, and release preparation. |
| [maintain-project-docs](../.agents/skills/maintain-project-docs/SKILL.md) | StopWatch doc-sync & SemVer gate. | Automatic doc-sync trigger matrix, banner/QA gallery refresh, tidy handoff, and SemVer version parity. |
| [boilerplate-upgrade](../.agents/skills/boilerplate-upgrade/SKILL.md) | Cross-boilerplate lineage & upgrade workflow. | Version status checks, changelog upgrade-notes review, safe 3-way manifest upgrades, pre-boilerplate adoption, and registry updates. |
| [stopwatch-quick-reference](../.agents/skills/stopwatch-quick-reference/SKILL.md) | Adapted from Casio's `stopwatch-user-qrc`; companion patterns checked against Radio Watch and Bear Watch HTML. | Offline owner card, print checks, and setup or diagnostics controls backed by firmware capabilities. |
| [stopwatch-device-bringup](../.agents/skills/stopwatch-device-bringup/SKILL.md) | Consolidates Casio's `m5stack-stopwatch-display-bringup` and `diagnose-stopwatch-black-screen`. | C152 power-up sequence, startup evidence, and conditional LVGL checks (including round circular RGBA replay captures). |
| [stopwatch-power-telemetry](../.agents/skills/stopwatch-power-telemetry/SKILL.md) | Adapted from Casio's `stopwatch-power-aod`; backed by `M5StopWatch-PowerDemo`. | M5Unified power data, `80/240 MHz` scaling, USB versus battery operation, and physical sleep and wake checks. |
| [stopwatch-ui-layout](../.agents/skills/stopwatch-ui-layout/SKILL.md) | Harvested from Casio, Bear Watch, and AMP Watch LVGL 9.6 tuning. | Circular `468×468` safe area, OPI PSRAM partial buffers, even `CO5300` invalidation, pre-baked sprites, and `#000000` AOD. |
| [stopwatch-sensors-audio](../.agents/skills/stopwatch-sensors-audio/SKILL.md) | Harvested from `M5StopWatch-UserDemo`, Casio, and AMP Watch. | `BMI270` IMU gestures, `M5IOE1` haptics, `ES8311` + `AW8737A` virtual-channel audio (no A2DP), and `RX8130` UTC RTC. |
| [stopwatch-storage-safemode](../.agents/skills/stopwatch-storage-safemode/SKILL.md) | Harvested from Casio and Bear Watch. | Versioned NVS persistence, `watch_config.h` secret safety, 3-strike Safe Mode, `esp_core_dump`, and 1 KB `HWCDC` buffering. |

## PixelPocket Colour skills

These project skills predate the boilerplate adoption. They carry PixelPocket-specific
procedures and are mirrored the same way (`.agents/skills/` ↔ `.github/skills/`).

| Task | Procedure |
|---|---|
| Native build, visual QA and physical-device flashing | [Build, test and flash](../.agents/skills/build-test-flash-stopwatch/SKILL.md), [LVGL UI testing](../.agents/skills/test-lvgl-ui/SKILL.md) |
| Watch hardware, panel setup and black-screen diagnosis | [M5Stack StopWatch](../.agents/skills/m5stack-stopwatch/SKILL.md), [display bring-up](../.agents/skills/m5stack-stopwatch-display-bringup/SKILL.md), [black-screen diagnosis](../.agents/skills/diagnose-stopwatch-black-screen/SKILL.md) |
| AOD, deep idle and battery/USB qualification | [Power and AOD](../.agents/skills/stopwatch-power-aod/SKILL.md) |
| Navigation, touch and round-screen layouts | [StopWatch layout design](../.agents/skills/design-stopwatch-layout/SKILL.md) |
| Firmware diagnosis | [ESP32 firmware debugging](../.agents/skills/debug-esp32-firmware/SKILL.md), [memory leaks](../.agents/skills/find-memory-leaks/SKILL.md), [ESP-IDF build checks](../.agents/skills/verify-esp-idf-build/SKILL.md) |
| Owner guide and developer documentation | [Documentation maintenance](../.agents/skills/maintain-stopwatch-docs/SKILL.md) |
| Generic ESP32 / LVGL references | [esp32](../.agents/skills/esp32/SKILL.md) (vendored), `platformio-dev-skill` (Git submodule, Apache-2.0, pinned in both skill folders) |

Command examples in these skills assume the Windows MSYS2 toolchain or a connected
watch as indicated. Paths that predate the move refer to `src/…`; the firmware now
lives under `02. Implementation/firmware/src/…`.
