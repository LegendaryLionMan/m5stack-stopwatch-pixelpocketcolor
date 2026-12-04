# PixelPocket Colour modules

| Module | Source | Responsibilities |
|---|---|---|
| Game | [src/game](../src/game/) | Portable pet state, care, progression, deterministic mini-games, sprite rules and save codec. |
| App and telemetry model | [src/app](../src/app/) | App contracts, configuration and the bounded log ring. |
| User interface | [src/ui](../src/ui/) | Shared LVGL screens, AOD, input dispatch and visual feedback. |
| Hardware abstraction | [src/hw](../src/hw/) | SDL2 and ESP32 adapters, panel initialization, feedback, power, storage, serial and device-only benchmarking. |
| Entry points | [Native](../src/main_native.cpp), [ESP32](../src/main_esp32.cpp) | Own the platform lifecycle and connect gameplay, UI, input, feedback and persistence. |
| Media | [Raw assets](../assets/raw/), [embedded assets](../src/assets/), [generators](../tools/) | Keep raw media and generated device data together with their regeneration workflow. |
| Owner guide and setup | [quick-reference.html](../quick-reference.html) | Printable controls and USB Web Serial settings, RTC and telemetry. |

The [architecture guide](../docs/ARCHITECTURE.md) documents the dependency rules
and persistence contract. The [PlatformIO configuration](../platformio.ini)
selects the native, production and benchmark entry points.
