# Architecture

Paths below are relative to [`firmware/`](firmware/) (`src/`, `include/`,
`assets/raw/`); the module inventory is in [MODULES.md](MODULES.md).

## Design goals

- Keep simulation and UI behavior testable on a desktop without the watch.
- Keep all M5Unified, Arduino, ESP32, SDL2, and sensor access inside the
  hardware/platform layer.
- Compile exactly one entry point and one hardware implementation per
  PlatformIO environment.
- Keep the game and UI independent of the M5Stack StopWatch hardware APIs.

## Runtime shape

```text
                         ┌──────────────────────────────┐
                         │         src/ui/               │
                         │ LVGL screens, widgets, input  │
                         └──────────────┬───────────────┘
                                        │ reads state,
                                        │ sends actions
                         ┌──────────────▼───────────────┐
                         │         src/game/            │
                         │ rules, state, events, saves  │
                         └──────────────┬───────────────┘
                                        │ queued events
                         ┌──────────────▼───────────────┐
                         │  platform entry point + HAL  │
                         └──────────────┬───────────────┘
                               ┌────────┴────────┐
                               │                 │
                    ┌──────────▼──────┐ ┌────────▼──────────┐
                    │ native / SDL2   │ │ M5Stack / M5Unified│
                    └─────────────────┘ └───────────────────┘
```

The platform loop reads input, advances the game, drains game events, updates
the UI, persists dirty state, then lets LVGL render. `game::Event` is the
platform-neutral bridge for sound, haptics, and UI notifications.

## Source map

```text
src/
├── main_native.cpp       # SDL2 simulator entry point and native QA modes
├── main_esp32.cpp        # Watch firmware entry point, boot health, AOD/sleep, profiling
├── app/
│   ├── watch_app.h       # Generic WatchApp interface & AppContext contract
│   └── watch_telemetry.* # DeviceConfig JSON parser/clamping and 24-entry LogRing
├── game/
│   ├── game.h            # Public game API and shared types
│   ├── game_types.h      # Enums, state, save schema constants
│   ├── game_internal.h   # Internal game-module bridge only
│   ├── engine.cpp        # State, actions, progression, decay, save validation
│   ├── minigame.cpp      # Deterministic mini-game RNG and game rules
│   ├── species.cpp       # Species metadata
│   └── sprite.cpp        # Procedural pet sprite
├── ui/
│   ├── ui_main.*         # Screen manager, burn-in-safe AOD layer, game-event UI reactions
│   ├── ui_screens.h      # Screen catalog and platform-neutral keys
│   ├── ui_*              # Screens, StageRenderCache, RGB565A8 sprite/icons, 2x bg
├── hw/
│   ├── hw_hal.h          # Platform-neutral hardware contract
│   ├── hw_native.cpp     # SDL2 input, audio, simulator save file, PNG capture
│   ├── hw_esp32.cpp      # M5Unified fast buttons, 45ms BMI270 IMU, speaker, NVS
│   ├── hw_display.*      # M5IOE1 panel power rails + CO5300 PSRAM LVGL display glue
│   ├── hw_feedback.*     # Queued multi-note chiptunes, multi-pulse haptics, quiet hours
│   ├── device_power.*    # M5PM1 telemetry, 80/240 MHz scaling, USB-safe light sleep
│   ├── device_storage.*  # 3-strike Safe Mode, ELF coredump summary, DeviceConfig NVS
│   ├── device_serial.*   # USB Web Serial @JSON CLI and STOPWATCH_BENCH endpoints
│   └── perf_bench.cpp    # Microsecond loop / draw / LVGL / DMA flush accumulator
└── assets/
    ├── assets.*          # Asset lookup API
    └── *.h               # Generated RGB565 / RGB565A8 / PCM C++ data
```

Supporting directories:

- `include/native/lv_conf.h` and `include/esp32/lv_conf.h` configure LVGL for
  their respective targets.
- `assets/raw/` contains source images/audio; `src/assets/*.h` contains
  generated C++ data.
- `tools/` holds deterministic native QA and asset conversion scripts.
- `qa_screenshots/` contains the visual regression baselines.
- `reference/` is for optional external hardware references, not runtime code.

## Dependency boundaries

### Game

`src/game/` is plain C++. It may depend on its own public/internal headers but
not on LVGL, Arduino, M5Unified, ESP32 APIs, or SDL2. The public API in
`game/game.h` is what the UI and platform layers should use.

### UI

`src/ui/` uses LVGL and plain C++ data/API contracts. It may read
`game::state()`, issue `game::apply()` actions, and respond to game events. It
must not include hardware headers or call platform time/sleep functions.

### Hardware

`src/hw/hw_hal.h` is the shared platform contract. `hw_native.cpp` and
`hw_esp32.cpp` implement that contract for their targets. `hw_display.*` is
device-only glue for the M5Unified display and touch controller. Shared
`hw_feedback.*` turns game events into HAL sound/haptic calls.

### Entry points

`platformio.ini` uses `build_src_filter` so the native environment compiles
`main_native.cpp` and `hw_native.cpp` while the device environment compiles
`main_esp32.cpp`, `hw_esp32.cpp`, and `hw_display.cpp`. Keep one implementation
of each entry point/HAL symbol per target.

## Persistence

The game owns serialization and validation (`save_pack` / `save_unpack`) and
does not know whether bytes live in a file or NVS. The platform layer handles
storage and keeps the primary and last-known-good backup slots. Invalid primary
data is rejected by the game before backup recovery is attempted. A full wipe
is signaled to the platform so both slots are removed. Offline stat decay is
intentionally paused.

When adapting the template, treat changes to the blob layout as a compatibility
change: update the version/size policy and regression cases together.

## Device-specific invariants

- Keep `board_build.arduino.memory_type = qio_opi` in the watch environment.
- Power `M5IOE1` rails (`gpio4`, `gpio5`, `gpio8`) before `M5.begin()`; use
  M5Unified/M5GFX only without adding standalone M5PM1 or M5IOE1 libraries.
- The CO5300 panel is a 468 × 468 circle. Critical content belongs inside the
  330 × 330 inscribed safe zone (69 px corner padding), with touch targets >= 44 px.
- Build and preview native UI before flashing.
