# Bug report

Use this file to resume a debug session, track defects, and keep the evidence behind a fix. Record release and acceptance checks in [Testing](TESTING.md) and link them from the finding when relevant.

## During a debug session

1. Read the active findings before testing. Update the matching case when a defect is already recorded. Assign the next unused `BUG-###` ID to a new finding and keep the ID if it is closed or reopened. Reread the index before saving if other sessions may be writing to it.
2. Record what you tested, what you saw, and how to repeat it. Distinguish source inspection, reported behavior, simulator or host tests, and physical device tests. Record the exact revision or working changes, build profile, and relevant setup with each result.
3. Update the case and active index together. Add a short session entry with the affected IDs, what changed, and the next useful check. A session can close with an open finding or an inconclusive result.
4. Close a defect as fixed after the relevant retest passes. Record the fix revision and the test outcome. If you cannot perform the retest, use **Fixed, retest pending**. If a defect is duplicated or ruled out, close it with the supporting evidence or link. Reopen the same ID if it returns.

**Status.** Open, Fixed, retest pending, Deferred, or Closed. Keep deferred cases in the active index with the condition that would bring them back.

**Severity.** Critical for severe data loss or an unusable device with no practical recovery. High for a blocked core workflow or major failure. Medium for an important problem with a workaround. Low for minor or cosmetic behavior. Choose the severity based on impact and record any uncertainty in the case.

Keep credentials and raw device dumps out of Git. Link to a redacted excerpt or give the location of an ignored local artifact when it helps someone repeat the check.

Keep project findings and sessions below the entry templates. New projects inherit these instructions and start with an empty log.

<details>
<summary>Copyable entries</summary>

**Active index row**

```markdown
| [BUG-001](#bug-001) | Short title | Severity | Status | Next action |
```

Replace the example with the case ID and use its lowercase form in the link.

**Finding**

```markdown
### BUG-###

**Title.** Short description of the symptom.
**Current state.** Severity, status, and latest verification date and revision.
**Impact.** Who or what is affected. Link a requirement if applicable.
**Setup.** Revision or working changes, profile, host or board, power and transport if relevant.
**Reproduction.** Steps or command, expected behavior, observed result, and frequency if known.
**Evidence.** Date, evidence type, and result. Link a file and line, test, or sanitized log.
**Diagnosis.** Suspected cause and what would confirm it. Record a confirmed cause when supported.
**Next action.** One concrete check or fix.
**Fix and retest.** Fix revision, retest setup and result, or what is still pending.
```

**Debug session**

```markdown
### YYYY-MM-DD · Short goal

- **Scope.** Profile, revision, and board or host tested.
- **Result.** Checks that ran, outcomes, and affected BUG IDs.
- **Handoff.** Next action or missing evidence.
```

</details>

<!-- project-bug-log -->

## PixelPocket Colour issue register

The December 2, 2026 source audit (detailed write-up:
[AUDIT-2026-12-02.md](AUDIT-2026-12-02.md)) reported BUG-01…48. The December 9
review re-verified every finding against the code, added the NEW-xx findings
below, applied the fixes and qualified them on the simulator and on a physical
StopWatch C152 (COM3). Source paths are relative to
`02. Implementation/firmware/`.

Status keys: **Fixed** (code changed, check named), **Fixed (HW)** (also
confirmed on the watch), **False positive**, **By design** (no change, reason
given), **Open**.

### Audit index (BUG-01…50)

| ID | Sev. | Area | Finding | Status · evidence |
|---|---|---|---|---|
| BUG-01 | CRITICAL | `src/hw/device_serial.cpp`, `src/game/engine.cpp` | Unbounded step count from Web Serial blocks the main loop | **Fixed (HW)** · serial batch capped at 10 000, engine at 100 000 with closed-form coin/XP maths; native test "BUG-01"; 4 ms reply on the watch |
| BUG-02 | HIGH | `src/game/engine.cpp` | Negative shift / invalid `Species` in `DebugSetSpecies` | **Fixed** · unsigned modulo; native test "BUG-02" |
| BUG-03 | HIGH | `src/game/sprite.cpp` | Unchecked `kLooks[]` / `kStageMods[]` index | **Fixed** · species and stage clamped in `sprite_select` |
| BUG-04 | HIGH | `src/game/engine.cpp` | `hatch_progress` truncated to 8 bits | **Fixed** · summed in 32 bits before clamping; native test "BUG-04" (768 steps hatch) |
| BUG-05 | HIGH | `src/game/engine.cpp` | Clean / heal / pet never refresh the stage | **Fixed** · `refresh_stage()` after each |
| BUG-06 | HIGH | `src/game/engine.cpp` | Coin Gain passive never applied | **Fixed** · steps, mini-game and engine awards; native test "BUG-06" |
| BUG-07 | HIGH | `src/hw/device_serial.cpp` | RTC write result ignored | **Fixed (HW)** · returns `setDateTime()`; year 1999 refused on the watch |
| BUG-08 | HIGH | `src/ui/ui_widgets.cpp` | Burst particles share one spot and velocity | **Fixed** · per-spawn hashed offsets; reference `07_pet_hug.png` updated after visual review |
| BUG-09 | HIGH | `src/hw/hw_native.cpp` | Simulator and device button contracts differ | **Fixed** · simulator mirrors the device: 380 ms hold, A on release, B on press, arcade repeat and A+B exit |
| BUG-10 | HIGH | `src/main_esp32.cpp` | Wake press from light sleep | **Fixed** (reinterpreted) · swallowing the wake press is intended, but BtnA's release still fired an action; now `suppress_buttons_until_release()` after wake. Needs a physical button retest |
| BUG-11 | MEDIUM | `src/game/minigame.cpp` | Retro Memory press flash hides the playback | **Fixed** · lead-in after a won round, presses ignored during playback; native test "BUG-11" |
| BUG-12 | MEDIUM | `src/hw/device_serial.cpp` | Tail of an oversized line runs as a command | **Fixed (HW)** · discard to newline; 600-byte line produced no reply, next command answered |
| BUG-13 | MEDIUM | `src/hw/device_serial.cpp` | `gmtime_r()` failure, truncated date fields | **Fixed (HW)** · checked result, validated ranges and days per month; Feb 30 and missing fields refused on the watch |
| BUG-14 | MEDIUM | `src/ui/ui_main.cpp` | `set_aod()` before `create()` lost | **Fixed** · pending request applied in `create()` |
| BUG-15 | MEDIUM | `src/hw/device_serial.cpp` | `hw_diag` busy-waits 70 ms | **By design** · developer diagnostic only; a 70 ms stall on request is acceptable |
| BUG-16 | MEDIUM | `src/hw/device_serial.cpp` | Every action triggers an NVS save | **Fixed** · only state-changing actions mark the save dirty; see NEW-01 for the coalescing |
| BUG-17 | MEDIUM | `src/game/engine.cpp` | All XP passive only applied to food | **Fixed** · `bonus_xp()` on every XP source; native test "BUG-17" |
| BUG-18 | MEDIUM | `src/game/species.cpp` | Sleep recovery +60 % vs advertised +20 % | **Fixed** · base recovery 6 per tick |
| BUG-19 | MEDIUM | `tools/build_assets.py` | Missing media skipped but header overwritten | **Fixed** · all headers built in memory; any missing input fails with exit 1 and writes nothing |
| BUG-20 | MEDIUM | `companion/index.html` | Reply callback registered after the write | **Fixed** · registered before the write |
| BUG-21 | MEDIUM | `companion/index.html` | Concurrent identical commands clobber each other | **Fixed** · FIFO of waiting requests per command |
| BUG-22 | MEDIUM | `companion/index.html` | No disconnect handling, unbounded log | **Fixed** · `navigator.serial` disconnect and read errors handled, log capped at 400 lines |
| BUG-23 | MEDIUM | `companion/index.html` | Empty field sends 0 and disables AOD | **Fixed** · whole-number validation before sending; the watch's `ok`/`error` shown |
| BUG-24 | LOW | `src/game/engine.cpp` | `force_care_branch` never read | **Fixed** · honoured by `refresh_stage()`; native test "BUG-24" |
| BUG-25 | LOW | `src/game/engine.cpp` | Save load leaves the mini-game active | **Fixed** · `minigame_reset()` on load and reset; native test "BUG-25" |
| BUG-26 | LOW | `src/game/minigame.cpp` | Unknown `MiniGameKind` stays active | **Fixed** · rejected; native test "BUG-26" |
| BUG-27 | LOW | `src/game/sprite.cpp` | Uninitialised palette slot | **Fixed** · value-initialised |
| BUG-28 | LOW | `src/game/minigame.cpp` | Timing cursor leaves the range on a long frame | **Fixed** · 64-bit step and ping-pong folding; native test "BUG-28" |
| BUG-29 | LOW | `src/game/game_types.h` | Misleading unused `SaveData` struct | **Fixed** · replaced by a comment describing the real 52-byte layout |
| BUG-30 | LOW | `src/ui/ui_menus.cpp` | "NEXT SPECIES" always resets to Pyrobit | **False positive** · `refresh_debug()` sets the row parameter to species + 1 |
| BUG-31 | LOW | `src/ui/ui_widgets.cpp` | Colour dropped when text unchanged | **Fixed** · colour compared with `lv_color_eq` |
| BUG-32 | LOW | `src/ui/ui_menus.cpp` | Stats extra scroll overrides scroll-into-view | **False positive** · 3 × 36 px rows + 2 × 4 px gaps fill the 116 px viewport exactly |
| BUG-33 | LOW | `src/ui/ui_menus.cpp` | Toast overlaps the first menu row | **Fixed** · menu toast anchored at y = 366 |
| BUG-34 | LOW | `src/ui/ui_background.cpp`, `ui_sprite.cpp` | Buffer freed before widgets (latent UAF) | **Fixed** · widgets deleted first |
| BUG-35 | LOW | `src/hw/hw_esp32.cpp` | `consume_tilt_wake(false)` drops the event | **By design** · a raise during active use is meant to be discarded |
| BUG-36 | LOW | `src/hw/hw_native.cpp` | Left and `A` keys share one flag | **Fixed** · per-key bitmask (with BUG-09) |
| BUG-37 | LOW | `src/hw/device_power.cpp` | VBUS guard fails open | **Fixed** · negative/unknown VBUS keeps the watch awake |
| BUG-38 | LOW | `src/hw/device_power.cpp` | Non-timer wake reported as Button | **By design** · only GPIO and timer wake sources are armed |
| BUG-39 | LOW | `src/app/watch_telemetry.cpp` | Clamping not reflected in `changed` | **Fixed (HW)** · compared after clamping; 3 000 000 000 s clamped to 300 s on the watch |
| BUG-40 | LOW | `src/app/watch_telemetry.cpp` | Floats dropped, invalid values answered `ok:true` | **Fixed (HW)** · any number accepted and rounded, bool or 0/1 flags, wrong types reject the whole patch with `invalid_value`; native test "BUG-40" |
| BUG-41 | LOW | `src/app/watch_telemetry.cpp` | Reply aliases the mutable log buffer | **Fixed** · message copied into the JSON document |
| BUG-42 | LOW | `tools/build_assets.py` | No `--check` mode | **Fixed** · `--check` (newline-normalised) added to native QA; output is byte-reproducible |
| BUG-43 | LOW | `tools/bench_hw.py` | Hard-coded esptool path, failure swallowed | **Fixed** · `python -m esptool` or PlatformIO copy; non-zero exit raised |
| BUG-44 | LOW | `tools/bench_hw.py` | Split replies lost | **Fixed** · line reassembly buffer |
| BUG-45 | LOW | `tools/build_icons.py` | Header comment says ARGB8888 | **Fixed** · documents planar RGB565A8 |
| BUG-46 | LOW | `tools/build_icons.py` | CRLF checkout breaks the byte check | **Fixed** earlier (`.gitattributes`, kept for the new path) |
| BUG-47 | LOW | `tools/qa_native.ps1` | `$ErrorActionPreference="Stop"` + native stderr on PS 7.3+ | **Closed** · GitHub Actions run 48415602058 ran the script under `/usr/bin/pwsh` (PowerShell 7, Ubuntu) end to end: native build, 53 + 5 tests, asset check and all eight replay comparisons passed |
| BUG-48 | LOW | `tools/bench_hw.py` | Uncaught `SerialException` | **Fixed** · clear message, exit 2 |
| BUG-49 | — | `src/hw/device_serial.cpp` | JSON payload not fully consumed | **Fixed (HW)** · confirmed real (ArduinoJson stops after the first value); `app::parse_object_payload()` requires exactly one object; trailing junk and concatenated objects refused with no side effect on the watch; native test "BUG-49" |
| BUG-50 | — | `tools/qa_native.ps1` | `Get-FileHash` missing in a subprocess | **Fixed** earlier (.NET SHA-256) |

### Review findings (NEW-01…17)

| ID | Sev. | Area | Finding | Status · evidence |
|---|---|---|---|---|
| NEW-01 | HIGH | `src/main_esp32.cpp`, `src/main_native.cpp` | Engine marks nearly every change dirty; each one wrote both NVS slots (several writes per second while walking) plus a 60 s checkpoint even when unchanged | **Fixed** · dirty saves coalesced to ≥ 5 s apart, identical blobs skipped; 20-action burst stayed at 43 ms per reply on the watch |
| NEW-02 | MEDIUM | `src/game/minigame.cpp` | Timing Strike sweet-spot nudge mixed degrees and tenths | **Fixed** |
| NEW-03 | MEDIUM | `src/game/engine.cpp` | Step XP passive truncated to zero | **Fixed** · native test "NEW-03" |
| NEW-04 | MEDIUM | `src/game/engine.cpp` | Clean always succeeded (XP farming) | **Fixed** · refused when spotless; native test "NEW-04" |
| NEW-05 | MEDIUM | `src/hw/hw_esp32.cpp` | Button-mode switch fired stray events (A after the A+B exit opened More; B auto-repeated on entry) | **Fixed** · suppressed until release on a mode change. Needs a physical button retest |
| NEW-06 | MEDIUM | `src/ui/ui_main.cpp` | Leaving the mini-game screen kept the engine locked | **Fixed** · `show()` stops the game |
| NEW-07 | MEDIUM | `src/ui/ui_stage.cpp` | Egg taps counted as 30 steps each | **Fixed** · `Action::HatchTap`; native test "NEW-07" |
| NEW-08 | LOW | `src/game/engine.cpp` | Vitamin before hatching, no stage refresh | **Fixed** |
| NEW-09 | LOW | `src/ui/ui_minigame.cpp` | Retro Memory result title | **Fixed** |
| NEW-10 | LOW | `src/ui/ui_minigame.cpp` | Timing toast during the pause between rounds | **Fixed** |
| NEW-11 | LOW | `src/game/engine.cpp` | Care EMA truncation bias | **Fixed** · rounding; reference `06_stats_dex.png` updated (care 70 → 71) after visual review |
| NEW-12 | LOW | `src/game/engine.cpp` | Dex trophy set when the egg was picked | **Fixed** · set on hatch; native test "NEW-12" |
| NEW-13 | LOW | `src/hw/device_serial.cpp` | `set_time` weekday default | **Fixed** · auto-computed |
| NEW-14 | LOW | `src/hw/device_serial.cpp` | Missing payload answered `unknown_cmd` | **Fixed (HW)** · `missing_payload` |
| NEW-15 | LOW | `src/ui/ui_widgets.cpp` | Particle flashed at its old position | **Fixed** |
| NEW-16 | LOW | `companion/index.html` | Click handlers without error handling | **Fixed** · errors logged |
| NEW-17 | LOW | `quick-reference.html` | Card said "Hold ≥ 1 s"; firmware long press is 380 ms (buttons) / 400 ms (touch) | **Fixed** · "~0.4 s" |

### UI / UX review (UX-01…15, 2026-12-10)

Found with the new simulator tour (`program.exe --ux-tour <dir>`, 225 frame
captures of every screen, effect and mini-game) and compared before / after.

| ID | Sev. | Area | Finding | Status · evidence |
|---|---|---|---|---|
| UX-01 | MEDIUM | `src/ui/ui_main.cpp`, `ui_widgets.cpp` | Particles from stage events kept flying over menus and mini-games | **Fixed** · effects routed to the visible screen only, `fx_clear()` on every screen change |
| UX-02 | MEDIUM | `src/ui/ui_widgets.cpp` | Menu row titles ran into the right-hand value ("Timing Strike" / "5 ROUNDS", "No hats yet" / "VISIT SHOP") | **Fixed** · `fit_row()` measures both; long value → small font, long title → ellipsis |
| UX-03 | LOW | `src/ui/ui_stage.cpp` | Pet nearly static when idle | **Fixed** · whole-pixel breathing bob + ground shadow |
| UX-04 | LOW | `src/ui/ui_stage.cpp` | Dark translucent disc behind the pet looked muddy | **Fixed** · glass dome (light gradient, rim, highlight) |
| UX-05 | LOW | `src/ui/ui_stage.cpp`, `ui_menus.cpp` | One weak particle per event (hug, feed, level-up, clean, heal) | **Fixed** · per-event effects in `stage_fx()` |
| UX-06 | LOW | `src/ui/ui_stage.cpp` | No feedback on egg taps, hatch was a hard swap | **Fixed** · wobble, dust, milestone rings, flash + pop-in |
| UX-07 | LOW | `src/ui/ui_stage.cpp` | Sleep shown only by a small Zzz badge | **Fixed** · dimmed dome, floating Z's |
| UX-08 | LOW | `src/ui/ui_title.cpp` | Title static; carousel swapped instantly | **Fixed** · shrink/pop transition, bob, halo, twinkles |
| UX-09 | LOW | `tools/build_assets.py` | Title background was an AI image with garbled text covered by a noisy pattern | **Fixed** · procedural pixel-art night sky (`procedural_title_background()`) |
| UX-10 | LOW | `src/ui/ui_minigame.cpp` | Berry Catch: flat navy box, sparkle/skull items, star catcher | **Fixed** · sky field, berry icon, the pet as catcher, catch/bomb feedback |
| UX-11 | LOW | `src/ui/ui_minigame.cpp` | Retro Memory pads identical when idle | **Fixed** · tinted pads, glow ring + bounce when lit |
| UX-12 | LOW | `src/ui/ui_minigame.cpp` | Timing Strike had no hit feedback besides a MISS toast | **Fixed** · breathing sweet spot, HIT/GREAT/PERFECT popups, rings, miss shake |
| UX-13 | LOW | `src/ui/ui_minigame.cpp` | Plain result card | **Fixed** · pop-in, reward count-up, 1–3 stars, confetti |
| UX-14 | LOW | `src/ui/ui_stage.cpp` | Evolution only blinked the sprite | **Fixed** · flash, ring, orbiting sparkles |
| UX-15 | — | `src/ui/ui_main.cpp` | AOD | **No change** · pure black with dim time is right for the AMOLED |
| UX-16 | MEDIUM | `src/ui/ui_minigame.cpp` | Berry Catch 3-star tier unreachable (needs 12, a perfect round scores ~9) | **Fixed** · tiers 4 / 7 (Kilo review of PR #2) |
| UX-17 | MEDIUM | `src/ui/ui_minigame.cpp` | Retro Memory could only show 0 or 3 stars (engine clears combo on a wrong pad) | **Fixed** · rounds won from the failing length; tiers 4 / 8 |
| UX-18 | LOW | `src/ui/ui_minigame.cpp` | Falling item and catcher used different spans, so equal percentages drifted apart at the edges | **Fixed** · shared span; reference `04_minigame.png` updated |
| UX-19 | LOW | `src/ui/ui_minigame.cpp` | Square floor corners spilled outside the rounded Berry field | **Fixed** · clip-corner restored |
| UX-20 | LOW | `src/ui/ui_minigame.cpp` | Memory pad pressed with BtnB (or the same pad twice) had no press feedback | **Fixed** · `pad_feedback()` on touch and BtnB |
| UX-21 | LOW | `src/main_native.cpp` | `--ux-tour` hid unwritable output folders, ran the GUI without a folder, and mixed with `--qa-shots` | **Fixed** · writable-folder probe, missing argument and conflicting modes exit 2 |
| UX-22 | LOW | `src/ui/ui_fx.cpp`, `ui_widgets.cpp` | New code used deprecated `lv_obj_add_flag` / `lv_obj_remove_flag` (build warnings) | **Fixed** · `lv_obj_set_ignore_layout` / `lv_obj_set_hidden` |
| UX-23 | LOW | `src/main_native.cpp`, `src/hw/hw_native.cpp` | `--ux-tour` treated every failed screenshot write as a skipped black frame and still exited 0 | **Fixed** · `hw::screenshot_was_blank()` separates black frames from write errors; errors fail the tour |
| UX-24 | LOW | `src/ui/ui_minigame.cpp` | Memory pad press feedback fired during playback and after the result card, when the engine ignores presses | **Fixed** · `pad_feedback()` only while active, not showing and no result; BtnB rings before the input |

### Hardware observations (2026-12-09, C152 on COM3)

- **OBS-01** · Before the sync the RTC read exactly one hour behind the PC
  (UTC+1): it held UTC from an earlier tool. The companion's clock sync and the
  epoch path with `tz_offset_s` both set local time; no firmware change.
- **OBS-02** · `get_status` reports a stored core dump (`task=BTC_TASK`). This
  firmware has no Bluetooth task, so the dump predates it; clear it from the
  companion when convenient.
- **OBS-03** · After an esptool RTS reset `reset_reason` reads `unknown`
  (ESP-IDF 4.4 has no USB reset code). Cosmetic.
- **OBS-04** · The serial `screen:Title` action followed by BtnB starts a new
  pet without the reset confirmation shown in Settings. Developer path only;
  left unchanged.

### Physical retests still needed

Buttons and touch cannot be driven over USB: retest BUG-10 and NEW-05 by hand
(tap BtnA to wake from light sleep on battery, leave Berry Catch with A+B, enter
it with B), plus the PPC-001…005 rows in [TESTING.md](TESTING.md).

### Boilerplate notes (for upstream)

- `test_hygiene.py` root allowlist omits `.vscode/` and `.idea/` although the
  boilerplate `.gitignore` ignores them; an IDE folder fails the local check.
- The `stopwatch-ui-layout` skill linked the template-only
  `src/modules/display_view.cpp`; this project points it at its own display code.
- `check_owner_card.py`'s browser probe expects the template card layout and is
  not part of this project's verification.
- `project.py init` takes the boilerplate version from `tools/branding.json`,
  which in a derived project is the app's version; it also dropped the
  project's `verification` list (kept now by the derived-project extension).
