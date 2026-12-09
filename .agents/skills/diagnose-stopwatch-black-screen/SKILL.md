---
name: diagnose-stopwatch-black-screen
description: Collect and interpret M5Stack StopWatch boot, reset, expander, and LVGL display diagnostics when the screen is black.
---

# Diagnose a Black StopWatch Screen

Capture full serial output at 115200 baud (`pio device monitor -p COM3 -b 115200`) from cold reset through recurring `[tamagotchi]` lines:
- `Could not start the StopWatch internal I2C bus` / `IO expander probe failed`: `In_I2C(47,48)` or `M5IOE1` `0x4F/0x6F` failed before panel rails turned on.
- `OPI-PSRAM` error / draw buffer allocation failure: ensure `board_build.arduino.memory_type = qio_opi` in `platformio.ini`.
- Zero brightness / stuck AOD: check `[tamagotchi] ... aod=off` and confirm active brightness >= 10% (`M5.Display.getBrightness()`).
- `[boot] reset_reason=panic/wdt` or `safe_mode=YES`: inspect `coredump` summary over Web Serial `get_status` / `get_logs`.
- Distinguish software `First LVGL flush reached the StopWatch display.` from physically visible pixels on the panel.
