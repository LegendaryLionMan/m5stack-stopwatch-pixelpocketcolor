# Testing and evidence

Run from the repository root with PlatformIO, Python 3.12 and SDL2 found through
`pkg-config` (MSYS2 UCRT64 on Windows, `libsdl2-dev` on the Linux CI runner).
Populate a new row when the source revision or test environment changes.

```powershell
python tools/project.py verify --native-only
python tools/project.py verify
```

Track defects and debug-session handoffs in [BUG_REPORT.md](BUG_REPORT.md).

<!-- project-evidence-log -->

## Project evidence

### Software evidence

| Date | Source revision | Requirements | Target and command | Result |
|---|---|---|---|---|
| 2026-12-10 | 2.2.0 candidate (graphics and animation pass) | PPC-001…003 | Windows SDL2, `program.exe --ux-tour` (225 frame captures, before and after) | Every screen, effect, menu and mini-game reviewed on contact sheets; UX-01…14 fixed (see `BUG_REPORT.md`), including effects leaking over menus (UX-01) and row text overlap (UX-02). Tour frames are deterministic (simulated 16 ms frames, fixed seed). |
| 2026-12-10 | 2.2.1 candidate (review fixes) | PPC-001…003 | Windows SDL2, `project.py verify`, `program.exe --ux-tour` | UX-16…24 fixed. Verify: 24 host tests, 53 + 5 native tests, 8/8 references, both ESP32 builds without warnings. Tour: 224 frames, one black fade frame skipped, exit 0; a blocked output file (folder at its path) fails the tour with exit 1. Hardware retest pending (watch failed USB enumeration). |
| 2026-12-10 | 2.2.0 candidate | PPC-001…003, PPC-006 | Windows SDL2, `tools/qa_native.ps1` (Windows PowerShell 5.1) | 53 save/game checks, five storage checks, icon and media header checks passed. Seven of eight references regenerated with `-UpdateReferences` after side-by-side review (new title sky, glass dome, Berry field, effects; `05_evolution_lv100.png` now captured after the opening flash); `08_aod_dim.png` unchanged. Re-run without update: all eight identical. |
| 2026-12-10 | 2.2.0 candidate | PPC-006 | `pio run -e m5stack-stopwatch -e m5stack-stopwatch-bench` | Both passed with no warnings. Production image 2 017 201 bytes (30.8 % of the app partition, +18.7 kB), static RAM 41 680 bytes (12.7 %). Not yet flashed: the watch was not connected; animation frame times on the C152 still to be measured. |
| 2026-12-10 | 2.2.0 candidate | PPC-006 | Windows, `python tools/security_audit.py`, `python -B -m unittest discover -s "03. Testing/host"` | Security audit clean; 24/24 host tests passed (version parity 2.2.0 across `branding.json`, README badge and CHANGELOG). |
| 2026-12-09 | 2.1.0 candidate (audit fixes + boilerplate v1.2.0 adoption) | PPC-001…006 | Windows SDL2, `tools/qa_native.ps1` (Windows PowerShell 5.1) | Passed 53 save/game checks (37 existing + 16 audit regressions), five storage checks, icon and media header checks (`build_assets.py --check` byte-identical), and all eight replay/reference comparisons at seed `0x9e3779b9`. `06_stats_dex.png` and `07_pet_hug.png` were regenerated after side-by-side review (NEW-11 care rounding, BUG-08 particle spread); the other six were unchanged. |
| 2026-12-09 | 2.1.0 candidate | PPC-006 | Windows, `python tools/security_audit.py` and `python -B -m unittest discover -s "03. Testing/host"` | Security audit clean; 24/24 host tests passed after the first local commit (`test_init_project_in_place_without_banner_render` clones committed `HEAD`), including root tidiness, skills parity, banner and gallery geometry, version parity and Markdown links. |
| 2026-12-09 | `dfbcb16` | PPC-001…003, PPC-006 | GitHub Actions `Verify` on `ubuntu-latest` (Python 3.12, `libsdl2-dev`, PowerShell 7), `python tools/project.py verify` | Passed: security audit, 24/24 host tests, `pwsh tools/qa_native.ps1` (53 + 5 tests, media check, all eight replay/reference images identical on Linux) and both firmware builds. Closes BUG-47. |
| 2026-12-09 | 2.1.0 candidate | PPC-006 | `pio run -e m5stack-stopwatch -e m5stack-stopwatch-bench` | Both passed with no warnings. Production image 1 998 509 bytes (30.5 % of the app partition), static RAM 39 336 bytes (12.0 %). |
| 2026-12-09 | 2.1.0 candidate | PPC-004, PPC-005 | Production firmware flashed to the C152 over USB-Serial/JTAG (COM3, auto-reset, no button needed); host script driving the `@JSON:` protocol | 33/33 protocol checks passed: CRLF, split and back-to-back framing; oversized line dropped whole (BUG-12); `missing_payload` (NEW-14); trailing-junk and concatenated payloads refused with no change (BUG-49); wrong-type patch rejected whole, float rounded, huge value clamped, 0/1 flag accepted, original config restored (BUG-39/40); year 1999, Feb 30 and missing fields refused, epoch + `tz_offset_s` sync set local time (BUG-07/13); 25-step action credited exactly (4 ms reply, BUG-01); 0 boot strikes, IMU present, OPI PSRAM 7.1 MB free, battery 4.1 V, VBUS 5.1 V. |
| 2026-12-09 | 2.1.0 candidate | PPC-003, PPC-004 | Same setup, behaviour script | 15/15 passed: serial navigation to More, Stats, Settings, Shop and Stage; `key_b` back from Stats; AOD engaged 5.3 s after a 5 s timeout and `wake` left it; CPU ≥ 80 MHz on USB; malformed `panel_test` payload refused without drawing; `hw_diag` answered; 20 back-to-back step actions at 43 ms each with save coalescing (NEW-01). |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-001, PPC-002, PPC-003, PPC-006 | Windows SDL2, `python tools/project.py verify --native-only` | Passed 37 save/game checks, five storage checks, the generated icon check, and all eight replay/reference comparisons at seed `0x9e3779b9`. Verified the Python-launched screenshot comparison after the BUG-50 fix. |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | Windows Git checkout with `core.autocrlf=true`, `python tools/build_icons.py --check` | Passed. The generated header kept LF and the same SHA-256 as the working copy (BUG-46). |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | C152 production firmware, `pio run -e m5stack-stopwatch` | Passed. Build used M5Unified 0.3.0, M5GFX 0.3.0, LVGL 9.6.0 and ArduinoJson 7.4.3. |
| 2026-12-04 | `f412e89` plus project-structure migration | PPC-006 | C152 benchmark firmware, `pio run -e m5stack-stopwatch-bench` | Passed. Build used M5Unified 0.3.1, M5GFX 0.3.1, LVGL 9.6.0 and ArduinoJson 7.4.3. |

The combined firmware build passed during the initial full verification run.
That run surfaced the Windows QA wrapper issue documented as BUG-50. The
native-only verification succeeded after its fix. The two firmware environments
resolved M5Unified and M5GFX versions independently in their local dependency
directories.

### Physical and owner acceptance

| Requirements | Setup | Check | Evidence |
|---|---|---|---|
| PPC-001, PPC-002 | Production firmware on StopWatch | Egg selection and hatch, care and evolution, all three mini-games, save retention after reboot | Pending on the migration revision |
| PPC-003 | Production firmware on StopWatch | Round-screen touch and both physical buttons, including back, long hold, and wake gestures; BUG-10 (BtnA tap wakes from light sleep without an action) and NEW-05 (A+B exit from Berry Catch, B entry) | Pending: buttons and touch cannot be driven over USB. Serial navigation and AOD/wake passed on 2026-12-09 |
| PPC-004 | USB and battery on StopWatch | Cold boot, AOD and wake, VBUS attach/detach, motion, RTC, speaker and haptics | Pending on the migration revision |
| PPC-005 | Chromium desktop + USB-connected StopWatch | QRC offline print, connect, configure, RTC sync, telemetry, disconnect and reconnect | Pending on the migration revision |

The [issue register](BUG_REPORT.md) tracks audit findings separately. Capture the
board, firmware revision, setup, action, and observed behavior when retesting.

## VIS-001 · Visual regression checks

Run `python tools/check_visuals.py` and `python tools/check_owner_card.py --responsive`.
Inspect the README at normal display size. Verify all controls against firmware before claiming hardware acceptance.

2026-12-17 · VIS-001 on 7f9ebfc with the proposed guide changes. Windows and Chromium passed six viewport checks from 360 to 1440 px, keyboard printing and one A4 page. The visual audit and documentation check passed. Device behavior remains unverified.
