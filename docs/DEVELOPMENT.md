# Development workflow

## Requirements

- PlatformIO Core (`pio`) and the PlatformIO native/Espressif toolchains.
- Python 3 for asset conversion.
- SDL2 development files matching the include/library paths in
  `platformio.ini` for the native build.
- Pillow and FFmpeg when rebuilding image/audio assets.
- A M5Stack StopWatch and a USB-C data cable only for hardware testing/flashing.

Install optional asset-generation dependencies only if you intend to regenerate
assets:

```powershell
python -m pip install Pillow
```

Install FFmpeg separately and ensure `ffmpeg` is on `PATH`.

## Build and preview

Build the simulator first:

```powershell
pio run -e native
.\.pio\build\native\program.exe
```

The native preview renders a 468 × 468 circular screen. Mouse/touch and
keyboard actions are available; the current pet hug can be previewed with `H`,
and burn-in-safe black Always-On Display (AOD) can be previewed with `O`.

Build firmware without flashing:

```powershell
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch-bench
```

Only flash when intentionally testing on hardware:

```powershell
pio run -e m5stack-stopwatch -t upload
```

For this watch's download mode, hold the power button until its green LED turns
on, then release and upload. Do not treat the firmware build command as a flash
command.

## Native regression QA

```powershell
.\tools\qa_native.ps1
```

This builds native and runs:

1. Game/save validation and deterministic gameplay checks.
2. Save-slot storage and backup-recovery checks in an isolated temporary
   directory.
3. Two fixed-seed screenshot runs.
4. Exact replay comparisons and comparisons against `qa_screenshots/`.

If a deliberate UI change alters a screenshot, inspect the generated image and
only then run:

```powershell
.\tools\qa_native.ps1 -UpdateReferences
```

References are only replaced if both screenshot runs match. Do not update
references merely to make a failing test pass.

## Asset pipeline

Raw source media is stored under:

```text
assets/raw/
├── images/
└── audio/
```

Regenerate embedded LVGL assets with:

```powershell
python tools\build_assets.py
```

`tools/build_assets.py` converts images/audio into generated C++ data under
`src/assets/`. Do not hand-edit generated headers; change the source media or
asset compiler and regenerate. Confirm asset provenance and license before
reusing any media in another project.

The procedural icon source and compiler are maintained by
`tools/build_icons.py`; inspect its usage/help before changing icon data.

## Device profiling & USB telemetry

Production firmware emits `[tamagotchi]` telemetry lines every 5 seconds and serves
`@JSON:` Web Serial commands at 115200 baud (connect in [quick-reference.html](../quick-reference.html)
to sync the RX8130CE clock or view logs). For microsecond loop/LVGL/flush metrics,
flash `m5stack-stopwatch-bench` (`STOPWATCH_BENCH=1`) and run:

```powershell
python tools\bench_hw.py --port COM3 --label run1
```

Capture data over serial under named, repeatable idle and active scenes.

These metrics do not measure battery life. Battery comparisons require
controlled physical-device runs with the same brightness, scene, audio/haptics,
starting charge, and timing. Do not claim a power saving based on simulator
results.

## Common rules

- Keep `src/game/` pure C++ and `src/ui/` free of device headers.
- Put hardware access in `src/hw/`; use `hw_hal.h` for shared contracts.
- Preserve `qio_opi` and M5Unified/M5GFX integration.
- Keep platform build filters consistent with the two entry points.
- Check round-screen bounds in the simulator before flashing.
- Keep changes surgical; do not commit `.pio/`, local simulator saves, or
  temporary QA output.
