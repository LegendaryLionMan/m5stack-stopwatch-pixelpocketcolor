# Development workflow

Project map:

- [Architecture](../02.%20Implementation/README.md): module and dependency boundaries,
  save storage and hardware invariants. [Module inventory](../02.%20Implementation/MODULES.md).
- [Verification evidence](../03.%20Testing/TESTING.md) and the
  [issue register](../03.%20Testing/BUG_REPORT.md).
- [Hardware playbook](HARDWARE-PLAYBOOK.md), [M5Stack ecosystem references](M5STACK-ECOSYSTEM.md),
  [skill inventory](SKILLS.md), [Git workflow](GIT-WORKFLOW.md),
  [structure policy](STRUCTURE-POLICY.md) and [boilerplate upgrades](BOILERPLATE-UPGRADES.md).
- Owner pages: the printable [quick reference](../quick-reference.html) and the
  [USB setup companion](../companion/index.html). The [user manual](USER_MANUAL.md)
  summarises both.
- [Reusing this project as a template](NEW_PROJECT_TEMPLATE.md) (prefer the boilerplate's
  `python tools/project.py new` for a fresh app).

## Requirements

- PlatformIO Core (`pio`) and the PlatformIO native/Espressif toolchains.
- Python 3.12 for `tools/project.py`, the host tests and the asset tools.
- SDL2 development files found through `pkg-config` (MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-SDL2`
  on Windows, `libsdl2-dev` + `pkg-config` on Linux).
- Pillow and FFmpeg for `tools/build_assets.py` (also used by its `--check` mode in QA).
- Chrome or Edge for `tools/make_gallery.py`.
- A M5Stack StopWatch and a USB-C data cable only for hardware testing/flashing.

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
keyboard actions are available (Left / `A` = BtnA, Right / Enter = BtnB, held
for 380 ms = long press, like the watch); the current pet hug can be previewed
with `H`, and burn-in-safe black Always-On Display (AOD) with `O`.

Build firmware without flashing:

```powershell
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch-bench
```

Only flash when intentionally testing on hardware:

```powershell
pio run -e m5stack-stopwatch -t upload
```

The USB-Serial/JTAG port normally resets into the bootloader on its own. If it
does not, hold the power button until the green LED turns on, release it and
upload again.

## Verification

```powershell
python tools/project.py verify --native-only   # security audit, host tests, native QA
python tools/project.py verify                 # plus production and bench firmware builds
```

`verify` runs the checks listed in `project-status.json`. The native QA script
(`tools/qa_native.ps1`, PowerShell 5.1 or 7) builds the simulator and runs:

1. Game/save validation, deterministic gameplay and audit regression checks.
2. Save-slot storage and backup-recovery checks in an isolated temporary directory.
3. Two fixed-seed screenshot runs, compared with each other and with
   `03. Testing/visual-references/`.
4. The generated icon and media header checks (`build_icons.py --check`,
   `build_assets.py --check`).

If a deliberate UI change alters a screenshot, inspect the generated image and
only then run:

```powershell
.\tools\qa_native.ps1 -UpdateReferences
python tools/make_gallery.py      # refresh the README gallery in qa_screenshots/
```

References are only replaced if both screenshot runs match. Do not update
references merely to make a failing test pass.

### UX tour (animation review)

The QA shots are single frames. To review motion (effects, transitions,
mini-games, evolution, AOD), the simulator can play a scripted tour of the
whole app and save numbered frame captures:

```powershell
.pio\build\native\program.exe --ux-tour .tmp\ux-tour
```

The tour runs on simulated 16 ms frames with the fixed QA seed, so two runs
produce the same frames. All UI effects (`src/ui/ui_fx.*`) are advanced by
the frame time, never by the wall clock or `lv_anim`, which keeps both the
tour and the pixel-exact QA deterministic.

## Asset pipeline

Raw source media is stored under `02. Implementation/firmware/assets/raw/`
(`images/`, `audio/`). Regenerate embedded LVGL assets with:

```powershell
python tools\build_assets.py          # --check verifies without writing
```

The compiler writes `02. Implementation/firmware/src/assets/` only when every
input is present; a missing file fails the run and leaves the headers untouched.
Do not hand-edit generated headers. Confirm asset provenance and license before
reusing any media in another project. Icons come from `tools/build_icons.py`
(planar RGB565A8; `--check` compares byte for byte).

## Device profiling & USB telemetry

Production firmware emits `[tamagotchi]` telemetry lines every 5 seconds and serves
`@JSON:` Web Serial commands at 115200 baud (use the [setup companion](../companion/index.html)
to sync the RX8130CE clock or view logs). Each command payload must be exactly one
JSON object. For microsecond loop/LVGL/flush metrics, flash `m5stack-stopwatch-bench`
(`STOPWATCH_BENCH=1`) and run:

```powershell
python tools\bench_hw.py --port COM3 --label run1
```

These metrics do not measure battery life. Battery comparisons require
controlled physical-device runs with the same brightness, scene, audio/haptics,
starting charge, and timing. Do not claim a power saving based on simulator
results.

## Common rules

- Keep `game/` and `app/` pure C++ and `ui/` free of device headers.
- Put hardware access in `hw/`; use `hw_hal.h` for shared contracts.
- Preserve `qio_opi` and M5Unified/M5GFX integration.
- Keep platform build filters consistent with the two entry points.
- Check round-screen bounds in the simulator before flashing.
- Keep changes surgical; do not commit `.pio/`, local simulator saves, or
  temporary QA output.
