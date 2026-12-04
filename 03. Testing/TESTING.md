# PixelPocket Colour verification

## Software evidence

Run from the repository root in Windows with PlatformIO, MSYS2 UCRT64 and
the SDL2 development libraries configured in [platformio.ini](../platformio.ini).
Populate a new row when the source revision or test environment changes.

```powershell
python tools/project.py verify --native-only
python tools/project.py verify
```

| Date | Source revision | Requirements | Target and command | Result |
|---|---|---|---|---|
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-001, PPC-002, PPC-003, PPC-006 | Windows SDL2, `python tools/project.py verify --native-only` | Passed 37 save/game checks, five storage checks, the generated icon check, and all eight replay/reference comparisons at seed `0x9e3779b9`. Verified the Python-launched screenshot comparison after the BUG-50 fix. |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | Windows Git checkout with `core.autocrlf=true`, `python tools/build_icons.py --check` | Passed. The generated header kept LF and the same SHA-256 as the working copy (BUG-46). |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | C152 production firmware, `pio run -e m5stack-stopwatch` | Passed. Build used M5Unified 0.3.0, M5GFX 0.3.0, LVGL 9.6.0 and ArduinoJson 7.4.3. |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | C152 benchmark firmware, `pio run -e m5stack-stopwatch-bench` | Passed. Build used M5Unified 0.3.1, M5GFX 0.3.1, LVGL 9.6.0 and ArduinoJson 7.4.3. |

The combined firmware build passed during the initial full verification run.
That run surfaced the Windows QA wrapper issue documented as BUG-50. The
native-only verification succeeded after its fix. The two firmware environments
resolved M5Unified and M5GFX versions independently in their local dependency
directories.

## Physical and owner acceptance

| Requirements | Setup | Check | Evidence |
|---|---|---|---|
| PPC-001, PPC-002 | Production firmware on StopWatch | Egg selection and hatch, care and evolution, all three mini-games, save retention after reboot | Pending on the migration revision |
| PPC-003 | Production firmware on StopWatch | Round-screen touch and both physical buttons, including back, long hold, and wake gestures | Pending on the migration revision |
| PPC-004 | USB and battery on StopWatch | Cold boot, AOD and wake, VBUS attach/detach, motion, RTC, speaker and haptics | Pending on the migration revision |
| PPC-005 | Chromium desktop + USB-connected StopWatch | QRC offline print, connect, configure, RTC sync, telemetry, disconnect and reconnect | Pending on the migration revision |

The [issue register](BUG_REPORT.md) tracks audit findings separately. Capture the
board, firmware revision, setup, action, and observed behavior when retesting.
