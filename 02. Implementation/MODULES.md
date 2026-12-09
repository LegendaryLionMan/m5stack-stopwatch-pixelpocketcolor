# PixelPocket Colour modules

| Module | Source | Responsibilities |
|---|---|---|
| Game | [firmware/src/game](firmware/src/game/) | Portable pet state, care, progression, deterministic mini-games, sprite rules and save codec. |
| App and telemetry model | [firmware/src/app](firmware/src/app/) | App contracts, configuration and the bounded log ring. |
| User interface | [firmware/src/ui](firmware/src/ui/) | Shared LVGL screens, AOD, input dispatch and visual feedback. |
| Hardware abstraction | [firmware/src/hw](firmware/src/hw/) | SDL2 and ESP32 adapters, panel initialization, feedback, power, storage, serial and device-only benchmarking. |
| Entry points | [Native](firmware/src/main_native.cpp), [ESP32](firmware/src/main_esp32.cpp) | Own the platform lifecycle and connect gameplay, UI, input, feedback and persistence. |
| Media | [Raw assets](firmware/assets/raw/), [embedded assets](firmware/src/assets/), [generators](../tools/) | Keep raw media and generated device data together with their regeneration workflow. |
| Owner guide and setup | [quick-reference.html](../quick-reference.html), [companion/index.html](../companion/index.html) | Printable controls; USB Web Serial settings, RTC and telemetry. |

The [architecture guide](README.md) documents the dependency rules
and persistence contract. The [PlatformIO configuration](../platformio.ini)
selects the native, production and benchmark entry points.
