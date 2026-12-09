---
name: m5stack-stopwatch-display-bringup
description: Initialize the M5Stack StopWatch panel and LVGL display using the proven M5IOE1 expander, M5Unified, and OPI PSRAM sequence.
---

# M5Stack StopWatch Display Bring-up

Verified against `M5Unified` / `M5GFX` (`board_M5StopWatch`):
- **Display**: `CO5300` QSPI AMOLED (`468 × 468`, `offset_x = 6`)
- **Internal I²C**: `I2C_NUM_0` (`SDA 47` / `SCL 48`), `M5IOE1` (`0x4F` / `0x6F`), `M5PM1` (`0x6E`)
- **Buttons / Touch / RTC**: `BtnA` (`GPIO 2`), `BtnB` (`GPIO 1`), `CST820B`, `RX8130CE`

## Required startup order (`src/hw/hw_display.cpp`)
1. Wait 100 ms for cold-start rail settling.
2. Start `m5::In_I2C.begin(I2C_NUM_0, 47, 48)`.
3. Probe `M5IOE1_Class` at `0x4F` / `0x6F` (20 attempts, 50 ms step).
4. Set `gpio4`, `gpio5`, and `gpio8` output-HIGH (`setHighImpedance(false)`, `setDirection(true)`, `digitalWrite(true)`) **before** `M5.begin()`.
5. Allocate dual `48`-line partial draw buffers in OPI PSRAM (`board_build.arduino.memory_type = qio_opi`), drive LVGL with **one** monotonic `lv_tick_inc()` loop, and log `"First LVGL flush reached the StopWatch display."` on first `flush_cb`.
