# PixelPocket Colour issue register

The December 2, 2026 source audit reported the findings below. The source
baseline for this migration is `f412e89`. The detailed audit remains in the
original local root `BUG_REPORT.md` where available. Audit findings are open
pending triage or reproduction unless this register records a disposition.

## Triage order

1. Start with the main-loop stall (`BUG-01`) and invalid game-state inputs
   (`BUG-02`, `BUG-03`).
2. Check progress, RTC acknowledgment and the owner-facing evolution, controls
   and wake issues (`BUG-04` through `BUG-10`).
3. Group the remaining issues into game and UI, device power and serial, browser
   setup, and generated-asset tooling. Keep each finding ID when recording a
   reproduction or resolution.

## Audit index

| ID | Severity | Area | Finding |
|---|---|---|---|
| BUG-01 | CRITICAL | `src/hw/device_serial.cpp` | Unbounded step count from Web Serial blocks the main loop for seconds |
| BUG-02 | HIGH | `src/game/engine.cpp` | `1u << index` with a **negative** shift count → UB + invalid `Species` |
| BUG-03 | HIGH | `src/game/sprite.cpp` | Unchecked `kLooks[]` / `kStageMods[]` index → out-of-bounds read |
| BUG-04 | HIGH | `src/game/engine.cpp` | `hatch_progress` truncated to 8 bits → large step batches award **zero** progress |
| BUG-05 | HIGH | `src/game/engine.cpp` | `clean()` / `heal()` / `pet()` never call `refresh_stage()` → stale evolution stage |
| BUG-06 | HIGH | `src/game/engine.cpp` | `Passive::CoinGain` (+20 % coins) is never applied |
| BUG-07 | HIGH | `src/hw/device_serial.cpp` | `M5.Rtc.setDateTime()` return value discarded → reports `ok:true` on failure |
| BUG-08 | HIGH | `src/ui/ui_widgets.cpp` | Every particle in a "burst" spawns at the same spot with the same velocity |
| BUG-09 | HIGH | `src/hw/hw_native.cpp` vs `hw_esp32.cpp` | Simulator and device implement **different** button contracts |
| BUG-10 | HIGH | `src/main_esp32.cpp` | The button press that wakes the device from light sleep is swallowed |
| BUG-11 | MEDIUM | `src/game/minigame.cpp` | Retro Memory: a pad press hides the sequence pad being shown |
| BUG-12 | MEDIUM | `src/hw/device_serial.cpp` | RX overflow resets the length **mid-line** → tail of an oversized line runs as a command |
| BUG-13 | MEDIUM | `src/hw/device_serial.cpp` | `gmtime_r()` failure is indistinguishable from a valid date; date fields are truncated |
| BUG-14 | MEDIUM | `src/ui/ui_main.cpp` | `set_aod()` before `create()` desynchronises the AOD state |
| BUG-15 | MEDIUM | `src/hw/device_serial.cpp` | `hw_diag` busy-waits 70 ms **inside** the main loop |
| BUG-16 | MEDIUM | `src/hw/device_serial.cpp` | Every successful Web Serial action triggers a full NVS save (flash wear) |
| BUG-17 | MEDIUM | `src/game/engine.cpp` | `Passive::AllXp` (+10 % all XP) only applies to food |
| BUG-18 | MEDIUM | `src/game/species.cpp` | Sleep recovery is +60 % but the UI advertises +20 % |
| BUG-19 | MEDIUM | `tools/build_assets.py` | Missing raw media is skipped but the header is still overwritten → build break, exit 0 |
| BUG-20 | MEDIUM | `quick-reference.html` | Reply callback registered *after* the write is awaited → fast replies dropped |
| BUG-21 | MEDIUM | `quick-reference.html` | Pending map keyed by command name → concurrent identical commands clobber each other |
| BUG-22 | MEDIUM | `quick-reference.html` | No Web Serial `disconnect` handling → UI claims "connected", log grows unbounded |
| BUG-23 | MEDIUM | `quick-reference.html` | Empty `set_config` field silently sends `0` → AOD disabled without warning |
| BUG-24 | LOW | `src/game/engine.cpp` | `force_care_branch` is written but never read (debug button is a no-op) |
| BUG-25 | LOW | `src/game/engine.cpp` | `save_unpack()` does not clear the mini-game module's `active` flag |
| BUG-26 | LOW | `src/game/minigame.cpp` | Unhandled `MiniGameKind` leaves the mini-game permanently active |
| BUG-27 | LOW | `src/game/sprite.cpp` | `build_palette()` leaves `pal.slot[kNone]` uninitialised and copies it |
| BUG-28 | LOW | `src/game/minigame.cpp` | Timing cursor reflection can leave the valid range on a long frame |
| BUG-29 | LOW | `src/game/game_types.h` | `SaveData` misdescribes the on-disk blob format (misleading, unused) |
| BUG-30 | LOW | `src/ui/ui_menus.cpp` | "NEXT SPECIES" debug button always resets to Pyrobit |
| BUG-31 | LOW | `src/ui/ui_widgets.cpp` | `list_set_value()` silently drops the colour when the text is unchanged |
| BUG-32 | LOW | `src/ui/ui_menus.cpp` | Stats page: the extra scroll overrides the "scroll selected into view" |
| BUG-33 | LOW | `src/ui/ui_menus.cpp` + `ui_widgets.cpp` | The toast banner overlaps the first menu row |
| BUG-34 | LOW | `src/ui/ui_background.cpp`, `ui_sprite.cpp` | `destroy()` frees the pixel buffer while widgets still reference the descriptor (latent UAF) |
| BUG-35 | LOW | `src/hw/hw_esp32.cpp` | `consume_tilt_wake(false)` destroys the pending wake event |
| BUG-36 | LOW | `src/hw/hw_native.cpp` | `SDLK_LEFT` and `SDLK_a` share one logical "down" flag |
| BUG-37 | LOW | `src/hw/device_power.cpp` | USB/VBUS guard fails open if the PMIC cannot report VBUS |
| BUG-38 | LOW | `src/hw/device_power.cpp` | Any non-timer wake cause is reported as `WakeCause::Button` |
| BUG-39 | LOW | `src/app/watch_telemetry.cpp` | `clamp_config()` mutation is not reflected in the `changed` return value |
| BUG-40 | LOW | `src/app/watch_telemetry.cpp` | Out-of-range / float config values are silently dropped, yet the device answers `ok:true` |
| BUG-41 | LOW | `src/app/watch_telemetry.cpp` | JSON `msg` aliases the mutable `LogRing` buffer instead of copying it |
| BUG-42 | LOW | `tools/build_assets.py` | No `--check` mode (unlike `build_icons.py`) → generated asset headers are never verified |
| BUG-43 | LOW | `tools/bench_hw.py` | Hard-coded esptool path; esptool failure is swallowed (`check=False`) |
| BUG-44 | LOW | `tools/bench_hw.py` | No reply reassembly buffer → replies split across reads are lost |
| BUG-45 | LOW | `tools/build_icons.py` | Header comment says ARGB8888; the tool actually emits planar RGB565A8 |
| BUG-46 | LOW | `tools/build_icons.py` | Fixed by preserving LF in the Git checkout of the generated header. See migration evidence below. |
| BUG-47 | LOW | `tools/qa_native.ps1` | `$ErrorActionPreference="Stop"` + native stderr writes → premature termination on PS 7.3+ |
| BUG-48 | LOW | `tools/bench_hw.py` | Uncaught `SerialException` for a missing / locked COM port |

## Protocol follow-up

**BUG-49 · Pending verification · PPC-005.** Check full consumption of each
JSON payload in [src/hw/device_serial.cpp](../src/hw/device_serial.cpp).
The December 3 template audit identified this as a candidate. PixelPocket
dispatches newline-delimited plain commands and `command:JSON` frames,
and sends `@JSON:` replies. The payload branches in `handle_command()`
delegate parsing to ArduinoJson. Verify whether parsing consumes the complete
payload before any setting, RTC or game action changes.

Keep the existing [owner card](../quick-reference.html) and serial client
contracts when qualifying a fix. Check that valid plain commands and JSON
objects retain their reply fields, LF and CRLF framing and optional trailing
whitespace are accepted, and split reads and adjacent complete lines are
handled once each. Check that malformed payloads, trailing non-whitespace and
concatenated payloads produce no side effects. Include oversized line
recovery as the separate `BUG-12` case. Use the production watch and
Chromium to confirm valid configuration and RTC changes after host fixture
checks. Behavior for incomplete or trailing payloads has yet to be reproduced.

## Migration handoff

- `BUG-46` was addressed by applying `text eol=lf` to
  `src/ui/ui_icons_data.h` in `.gitattributes`. This keeps the generator's
  byte-exact check consistent with a Windows checkout.
- **BUG-50 · PPC-006.** From a PowerShell 7 terminal, the Python verification
  wrapper's Windows PowerShell subprocess could not discover `Get-FileHash`.
  The screenshot generation succeeded and comparison stopped at the missing
  cmdlet. The [native QA script](../tools/qa_native.ps1) now computes the same
  SHA-256 digests with a .NET stream. The Python-launched native verification
  passed with all eight existing screenshot references on December 4, 2026.
- Follow [TESTING.md](TESTING.md) for the current software results and physical
  verification still to run.
