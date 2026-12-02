---
name: stopwatch-power-aod
description: M5Stack StopWatch AMOLED burn-in-safe Always-On Display, M5PM1 telemetry, 80/240 MHz CPU scaling, and USB-safe light sleep.
---

# StopWatch Power, AMOLED AOD & Sleep

- **M5PM1 Telemetry (`src/hw/device_power.cpp`)**: Poll battery %, mV, VBUS mV, and charging at 1 Hz (`kPowerPollMs = 1000`).
- **Burn-In-Safe Stage-1 AOD (`src/ui/ui_main.cpp`)**: After `aod_timeout_s` (25 s), overlay pure `#000000` AMOLED screen with subtle minute-based pixel shift and lower brightness (`28`). Wake immediately on tap, button, or BMI270 wrist-raise tilt wake.
- **USB-Safe Stage-2 Battery Light Sleep**: Never invoke `esp_light_sleep_start()` when USB VBUS `>= 4000 mV` or charging (otherwise COM3 drops). On battery only after `sleep_timeout_s`, call `M5.Display.sleep()` and arm `gpio_wakeup_enable(GPIO_NUM_1/2, GPIO_INTR_LOW_LEVEL)`.
- **Adaptive CPU Clock**: `240 MHz` during active mini-games, evolution, and 4 s post-input; `80 MHz` when idle (never `40 MHz`).
