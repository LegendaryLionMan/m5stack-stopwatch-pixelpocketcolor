# Changelog

All notable changes to PIXELPOCKET COLOR on M5Stack StopWatch are documented in this file.

## [Unreleased]

- Generate the numbered README and offline card from one dial capture. Check visual drift, printed output and accessible tap targets in CI.
- Restore the habitat banner through the app-specific generator on every release.

## [2.3.1] - 2026-12-17

### Changed
- **Boilerplate Upgrade (`v1.7.2` → `v1.7.8`)**: Synced managed tooling, host tests, workflows (`auto-release.yml`, `deps-check.yml`, `pages.yml`, `security-scan.yml`), skills, `WRITING-GUIDE.md`, `VISUAL-GUIDE.md`, `GLOSSARY.md`, and `tools/check_documentation.py` (wired into `.github/workflows/verify.yml`), added tag-SHA binding to `.github/workflows/release.yml`, and synced `05. Go-Live/RELEASE.md`.

### Pull requests
- chore(boilerplate): upgrade to v1.7.8 (#12)

## [2.3.0] - 2026-12-16

### Changed
- Synced StopWatch boilerplate `v1.7.2`: added blocking release security gate (`tools/security_gate.py`, credentials + `.gitignore` verification, CycloneDX SBOM, SLSA build provenance), opt-in dependency health & update checks (`tools/deps_check.py`, `tools/deps-policy.json`, Dependabot), ESP32-S3 Flash/DRAM budget scorecard (`tools/firmware_budget.py`), `security-and-deps` skill parity, hardened `.gitignore`, and unified `auto-release.yml` on-merge automation.
- Synced boilerplate `v1.7.1` (`04. Documentation/STACK-REFERENCE.md`, `lvgl.io/docs/open` & C152 full-stack docs/skills, `tools/bench_hw.py` `esptool v5` reset handling, `tools/check_owner_card.py` Playwright fallback, and `tools/build_pages_hub.py` + `pages.yml` ESP Web Tools hub).
- Upgraded managed boilerplate tools, host tests, skills, and `.githooks/pre-push` to [`v1.6.0`](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate/releases/tag/v1.6.0), pinned `platformio.ini` dependencies (`@0.3.0` / `@9.6.0` / `@7.4.3`), bumped `pages.yml` actions (`@v6`/`@v5`/`@v5`), switched `verify.yml` to `doctor --offline`, set `branding.json` `homepage`, pruned superseded duplicate skills, and enabled GitHub CodeQL scanning.
- Synced managed boilerplate tools, host tests, skills, and governance docs from `v1.2.0` to [`v1.4.1`](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate/releases/tag/v1.4.1) (plus post-`v1.4.1` `tools/security_audit.py` CodeQL taint fix and `tools/embed_companion.py` manifest `merge` classification), adding `boilerplate-contribute`, `.github/ISSUE_TEMPLATE/boilerplate_learning.md`, and `python tools/project.py lock`/`unlock` multi-LLM coordination.

### Pull requests
- chore(boilerplate): upgrade managed files from v1.2.0 to v1.4.1 (#4)
- chore(boilerplate): upgrade to v1.5.0 (bidirectional online freshness) (#6)
- chore(boilerplate): upgrade to v1.6.0 (fleet hardening, pinned deps & SDL2 CI) (#7)
- chore: sync boilerplate v1.7.1 full-stack docs, esptool v5 bench & ESP Web Tools hub (#8)
- chore(security): sync StopWatch boilerplate v1.7.2 security gate & auto-release (#9)

## [2.2.1] - 2026-12-10

### Fixed — review of 2.2.0 (see `03. Testing/BUG_REPORT.md`, UX-16..UX-24)
- Mini-game stars: Berry Catch can reach three stars (4 / 7 catches) and Retro
  Memory counts rounds won (4 / 8), so one and two stars appear too.
- Berry Catch: the falling berry and the catcher share one span, so they line
  up at the field edges; the grassy floor no longer spills past the rounded
  corners.
- Retro Memory: pads bounce and ring for every press that counts (touch and
  button B, the same pad twice included), and stay quiet during playback and
  after the result card opens.
- Simulator `--ux-tour`: a missing or unwritable output folder, a missing
  folder argument, mixing with `--qa-shots` and failed screenshot writes now
  exit with an error; only black fade frames are skipped.
- Build: no deprecated LVGL flag calls left (no compiler warnings).

## [2.2.0] - 2026-12-10

### Added — graphics and animation pass (see `03. Testing/BUG_REPORT.md`, UX-01..UX-15)
- A tick-driven effects layer (`src/ui/ui_fx.*`): icon bursts, confetti, bubbles
  and crumbs, floating text, expanding rings and screen flashes, all from fixed
  pools and advanced by the frame time so the simulator QA stays pixel-exact.
- Stage: the pet breathes (idle bob with a ground shadow), the dome is now
  glass instead of a dark disc, egg taps wobble the egg and puff dust (milestone
  rings at one and two thirds), hatching flashes and pops the pet in, hugs
  squeeze and throw hearts, food from the Feed menu flies to the pet for a
  chomp with crumbs, level-ups throw confetti with a "LV.n" popup, cleaning
  blows bubbles, healing pulses green, sleep dims the dome and floats Z's,
  coins show "+nC" popups, the XP rim glides and fireflies come out at night.
- Evolution: a white flash, a gold ring and sparkles orbiting the pet.
- Title: a new procedural pixel-art night sky (replaces the AI image with
  garbled text), the carousel shrinks the old companion away and pops the new
  one in, the portrait breathes, the medallion pulses and the sky twinkles.
- Menus: rows cascade in and the selected row nudges.
- Mini-games: Berry Catch has a sky field with a grassy floor, a new berry
  icon, the player's own pet as the catcher, catch sparkles and "+1", bomb
  shake; Timing Strike has a breathing sweet spot, HIT / GREAT / PERFECT
  popups and miss shake; Retro Memory pads keep their colour when idle, glow
  and bounce when lit; the result card pops in, counts the rewards up and
  awards one to three stars.
- Simulator `--ux-tour <dir>` mode: a scripted, deterministic tour of the
  whole app that saves frame captures for animation review.

### Fixed
- Particles from stage events no longer draw over menus and other screens;
  effects are cleared on every screen change (UX-01).
- Menu rows no longer let the title run into the value ("Timing Strike" /
  "5 ROUNDS", "No hats yet" / "VISIT SHOP"): long values drop to the small
  font and long titles end with an ellipsis (UX-02).

### Changed
- GitHub language statistics: generated asset headers are marked
  `linguist-generated`, `lv_conf.h` and the mirrored skill examples
  `linguist-vendored`, and firmware headers count as C++ (the app is C++20).
- The README banner is rebuilt by `tools/make_gallery.py` from the
  quick-reference logo and the real home-screen capture.

## [2.1.0] - 2026-12-09

### Fixed — audit of 2026-12-02 plus follow-up review (see `03. Testing/BUG_REPORT.md`)
- Game engine: bounded step batches (BUG-01), safe species indexing (BUG-02/03),
  32-bit hatch progress (BUG-04), stage refresh after every care action (BUG-05),
  the Coin Gain, All XP and Step XP passives (BUG-06, BUG-17, NEW-03), sleep
  recovery matching the advertised +20 % (BUG-18), the care-branch test switch
  (BUG-24), save loads clearing mini-game state (BUG-25), unbiased care averaging
  (NEW-11), Dex entries earned by hatching (NEW-12), Clean refusing a spotless pet
  (NEW-04), Vitamins only after hatching (NEW-08) and egg taps no longer counted
  as steps (NEW-07).
- Mini-games: Retro Memory playback no longer hidden by press flashes (BUG-11),
  unknown kinds rejected (BUG-26), Timing Strike cursor kept on the ring on long
  frames (BUG-28) with the sweet-spot nudge in the right units (NEW-02), correct
  result titles and toasts (NEW-09, NEW-10), leaving the screen stops the game
  (NEW-06).
- UI: particle bursts spread out (BUG-08, NEW-15), AOD requests before
  `create()` kept (BUG-14), list colours always applied (BUG-31), toasts clear the
  first menu row (BUG-33), widgets deleted before their pixel buffers (BUG-34).
- Device: the simulator now implements the device button contract (BUG-09,
  BUG-36); the press that wakes the watch from light sleep and a press spanning an
  arcade-mode switch no longer trigger actions (BUG-10, NEW-05); dirty saves are
  coalesced to one NVS write per 5 s and identical blobs are skipped (NEW-01,
  BUG-16); an unreadable VBUS keeps the watch awake (BUG-37).
- USB serial protocol: oversized lines dropped whole (BUG-12), validated RTC
  dates and reported RTC write failures (BUG-07, BUG-13, NEW-13), payloads must be
  exactly one JSON object (BUG-49), missing payloads reported (NEW-14), config
  patches accept any number, reject wrong types whole and report `invalid_value`
  (BUG-39, BUG-40), log text copied into replies (BUG-41).
- Setup page: replies matched in order and registered before the write
  (BUG-20, BUG-21), unplugging detected and the log bounded (BUG-22), empty or
  non-numeric timer fields refused with the watch's answer shown (BUG-23),
  handler errors logged (NEW-16).
- Tools: `build_assets.py` writes nothing when an input is missing and has a
  `--check` mode used by native QA (BUG-19, BUG-42); `bench_hw.py` finds esptool
  portably, reassembles split replies and reports a busy port (BUG-43, BUG-44,
  BUG-48); `build_icons.py` header comment corrected (BUG-45).
- Owner card: the long-press time reads ~0.4 s like the firmware (380 ms buttons,
  400 ms touch), not 1 s.

### Changed — adopted the M5Stack StopWatch boilerplate v1.2.0
- Firmware moved to `02. Implementation/firmware/` (`src/`, `include/`,
  `assets/raw/`); simulator references moved to `03. Testing/visual-references/`.
- Added the boilerplate's lineage block, `tools/project.py` (with a marked
  derived-project extension that runs this project's verification list),
  upgrade/security/branding tools, host hygiene tests, CI workflows (verify,
  release, pages), Git hooks, governance files and the nine boilerplate skills;
  existing project skills are mirrored in `.agents/skills/` and `.github/skills/`.
- Split the Web Serial setup hub out of `quick-reference.html` into
  `companion/index.html`; the owner card stays printable and offline.
- Added `tools/branding.json`, the rendered README banner, `tools/make_gallery.py`
  and the 6-shot `qa_screenshots/` gallery.
- The native build takes SDL2 flags from `pkg-config` and builds on Linux CI.
- Vendored `platformio-dev-skill` (Apache-2.0) in place of the Git submodule.
- Native self-tests grew from 37 to 53 checks (audit regressions).

### Project workflow

- Added lifecycle documents for requirements, planning, implementation,
  testing, development and release, along with repository PR guidance.
- Kept the generated icon header in LF format during Git checkout so Windows
  native QA can compare it byte for byte (BUG-46).
- Used .NET SHA-256 in native QA so the project verification command can compare
  screenshots when its Windows PowerShell subprocess lacks `Get-FileHash`
  (BUG-50).

## [2.0.0] - 2026-12-01

### Hardware, Power & Performance Architecture
- Added mandatory `M5IOE1` (`0x4F` / `0x6F` over `In_I2C(47, 48)`) panel rail bring-up (`gpio4`, `gpio5`, `gpio8`) before `M5.begin()` so cold battery boots always power the `468x468` CO5300 AMOLED panel cleanly.
- Eliminated duplicate LVGL ticks and duplicate `M5.update()` calls per frame; switched `LV_DEF_REFR_PERIOD` to `16` ms with `IRAM_ATTR` hot LVGL hooks (`include/esp32/lv_attr_esp32.h`) and `-O2` pixel-upscaling paths (`WATCH_HOT_FN`).
- Trimmed `LV_DRAW_SW_SUPPORT_*` codecs on ESP32 to `RGB565`, `RGB565A8`, and `A8`, converting all 10 portraits, 24 UI icons, and the procedural `128x128` pet sprite buffer to planar `LV_COLOR_FORMAT_RGB565A8`.
- Added 3-strike Safe Mode (`boot_strikes >= 3`), ELF coredump summary/erase support (`device_storage.*`), adaptive `80/240 MHz` CPU scaling, `45 ms` throttled BMI270 step/shake/tilt-wake IMU sampling, non-blocking multi-note 8-bit chiptunes + multi-pulse vibration trains (`hw_feedback.*`), and USB-safe `GPIO_NUM_1/2` battery light sleep (`device_power.*`).
- Added `app::DeviceConfig`, `app::LogRing`, `@JSON:` USB Web Serial telemetry & bench protocol (`device_serial.*`), and `[env:m5stack-stopwatch-bench]` (`STOPWATCH_BENCH=1` + `tools/bench_hw.py`).

### Visual, UX & Native QA Fixes
- Aligned panel geometry and assets cleanly to native `468x468` (`234x234` 2x sky/backdrop upscaler, cleaned `bg_title` nebula center, border flood-fill tight-cropped `48x48` transparent `RGB565A8` portraits).
- Added burn-in-safe `#000000` AMOLED Always-On Display mode with minute pixel-drift (`ui::set_aod` + simulator hotkey `O` + `08_aod_dim.png` golden check).
- Fixed Stage rim arc geometry (`142..218` deg left XP, `322..38` deg right Care filling bottom-up), chord-safe `256x46` pill HUD, non-overlapping `44x44` curved dock buttons, `StageRenderCache` zero-flush idle gating, dark contrast banners on `Evolution`, stretched `LV_IMAGE_ALIGN_STRETCH` icons/stars, `SleepToggle` toast polarity, and `toast()` un-hiding after expiry.
- Fixed Menus & Stats (`3x36` exact row list height, dark card backing behind XP/Trophy Dex, Coins row & live stats tick, visible Reset confirm modal, `More` parent navigation hierarchy, and full hardware `A/B/ALong` row cursor navigation).
- Fixed all 3 mini-games (`BerryCatch` local field coordinates, touch drag `LV_EVENT_PRESSING`, auto-catch collision, instant `A/B` arcade repeat without `ALong` exit conflict; `TimingStrike` `cos`/`sin` alignment & full-ring tap; `RetroMemory` hardware cursor highlight; centered Result `OK`).
- Added owner printable QRC & browser Web Serial hub (`quick-reference.html`).
