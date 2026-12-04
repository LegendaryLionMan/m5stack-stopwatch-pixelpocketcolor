# M5Stack StopWatch sources and tools

Reviewed 2026-12-03. This is the starting list for work on the M5Stack StopWatch C152. Watch the GitHub Releases and Issues tabs for the components an app uses. Link the exact release, commit, or vendor example in the project plan whenever adopting a dependency or porting a reference.

## Official M5Stack sources

| Source | Reach for it when |
|---|---|
| [M5Stack GitHub organization](https://github.com/m5stack) | Finding a board demo, a peripheral driver, or an upstream issue. |
| [C152 hardware manual](https://docs.m5stack.com/en/core/StopWatch) | Checking board revisions, pin maps, schematics, datasheets, and download mode. |
| [M5StopWatch-UserDemo](https://github.com/m5stack/M5StopWatch-UserDemo) | Comparing the vendor's board bring-up and peripheral evaluation code with the behavior of our apps. |
| [M5Unified](https://github.com/m5stack/M5Unified) | Using buttons, touch, power, RTC, mic, speaker, or IMU from Arduino. This is a starter dependency. |
| [M5GFX](https://github.com/m5stack/M5GFX) | Investigating CO5300 detection, dimensions, drawing, fonts, or sprites. This is a starter dependency. |
| [M5PM1](https://github.com/m5stack/M5PM1) | Checking how the PMIC reports voltage and charge state or controls power. Use the M5Unified power API first for a project on this stack. |
| [M5IOE1](https://github.com/m5stack/M5IOE1) | Looking up expander pin direction, input/output, or panel power sequencing. The starter already uses the class bundled in M5Unified. |
| [M5Stack Arduino ESP32 core](https://github.com/m5stack/arduino-esp32) | Comparing M5Stack's Arduino Board Manager setup and board-specific definitions. The starter's build is pinned separately in PlatformIO. |
| [UiFlow MicroPython](https://github.com/m5stack/uiflow-micropython) and [StopWatch UiFlow guide](https://docs.m5stack.com/en/uiflow2/stopwatch/program) | Prototyping a hardware interaction with UiFlow or comparing its board support. |
| [M5Burner downloads](https://docs.m5stack.com/en/download) and [C152 factory restore](https://docs.m5stack.com/en/guide/stopwatch/restore_factory) | Recovering the official factory image or trying vendor firmware. Confirm the target image and what it overwrites before flashing. |

## Build, flashing, and UI upstreams

| Repository | Reach for it when |
|---|---|
| [PlatformIO Espressif 32](https://github.com/platformio/platform-espressif32) | Checking firmware toolchain packages, board definitions, or the meaning of a build flag. |
| [Espressif esptool](https://github.com/espressif/esptool) | Diagnosing USB upload, bootloader mode, flash layouts, and install artifacts. |
| [ESP-IDF](https://github.com/espressif/esp-idf) | Investigating ESP32-S3 sleep, wake sources, BLE, NVS, USB and peripheral behavior. Match the docs to the framework version used by the build. |
| [LVGL](https://github.com/lvgl/lvgl) | Designing a graphical preview or reviewing buffers, refresh costs, and input handling for an LVGL-based app. |

## Community projects to follow

| Repository | What to look at |
|---|---|
| [jacobe603/m5stack-stopwatch-reference](https://github.com/jacobe603/m5stack-stopwatch-reference) | C152 hardware notes and a multi-app reference with emphasis on hardware verification. |
| [ochyai/m5stack-stopwatch-simulator](https://github.com/ochyai/m5stack-stopwatch-simulator) | macOS simulation using production C++, input replay, font metrics and golden frames. |
| [vokako/kiro-stopwatch](https://github.com/vokako/kiro-stopwatch) | BLE interaction, motion and microphone paths, macOS companion and browser setup. |
| [GOROman/muse-stopwatch](https://github.com/GOROman/muse-stopwatch) | C152 wearable app and its companion approach. |
| [wujin941005/stopwatch-hub](https://github.com/wujin941005/stopwatch-hub) | Multi-app C152 firmware hub and app navigation patterns. |
| [Adolanium/hermes-gadget-sdk](https://github.com/Adolanium/hermes-gadget-sdk) | Voice and text workflows across ESP32 firmware, host client, and simulator. |
| [bmorcelli/Launcher](https://github.com/bmorcelli/Launcher) | Community multi-firmware launcher patterns. Check the supported device list before using it on C152. |
| [LegendaryLionMan/m5stack-stopwatch-casio](https://github.com/LegendaryLionMan/m5stack-stopwatch-casio) | Existing project-family reference for watch UI, desktop QA, USB setup and telemetry. The StopWatch template maintains the full sibling-project review. |

## Where our telemetry came from

- **Radio Watch and Casio** use the official [M5Unified power API](https://github.com/m5stack/M5Unified/blob/master/src/utility/Power_Class.hpp) in each project's `src/hw/device_power.cpp`. Radio reads battery percentage, battery voltage, VBUS voltage and charge state. Its adapter treats unavailable voltage values as absent and checks VBUS or charge state before battery sleep. The serial and setup presentation are project code.
- **Bear Watch** uses `M5.Power.getBatteryLevel()` for diagnostics and serial status in `src/main_esp32.cpp`. Its broader status payload comes from the app.
- **Future ports** can start with the vendor method and the sibling adapter that exercised it. Record the M5Unified version and verify units, unavailable values, USB versus battery readings, and any sleep behavior on a physical watch.

Before copying code or media, review the upstream license, retain required notices, and record the source revision. For upgrades, review upstream changes and run the relevant native, firmware, and physical checks against the selected version.
