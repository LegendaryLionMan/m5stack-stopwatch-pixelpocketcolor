# Reuse this project as a new-project template

> For a new StopWatch app, start from the
> [boilerplate](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate)
> (`python tools/project.py new`). This guide covers reusing PixelPocket itself; its
> `src/…` paths now live under `02. Implementation/firmware/src/…`.

This repository is a working example of a **dual-target PlatformIO + LVGL
application** for an M5Stack StopWatch, not a generic product starter. Reuse its
architecture and build workflow; deliberately replace its pet-game rules,
brand, assets, and save schema.

## Choose what you are starting

### A different M5Stack StopWatch application

Keep the two-target structure and hardware layer. Replace the game/application
domain under `src/game/`, then build new screens under `src/ui/`. Retain the
native simulator as the fast UI preview and regression target.

### A different M5Stack device

Keep the platform-neutral app/UI split, but treat the device environment,
display glue, pin/peripheral setup, memory map, and screen geometry as new
hardware work. Do not copy the StopWatch's board ID, PSRAM configuration, touch
mapping, partitions, or display assumptions without verifying them for the new
board.

### A non-M5Stack product

Reuse only the pure application logic, UI patterns, test methods, or asset
pipeline that fit. Replace the board environment and HAL implementation. The
StopWatch hardware instructions do not apply.

## Template inventory

| Reusable foundation | Project-specific material to replace or review |
|---|---|
| `src/main_native.cpp` / `src/main_esp32.cpp` two-target entry-point pattern | Product/game name, startup flow, and input mapping |
| `src/hw/hw_hal.h` abstraction pattern | Device-specific HAL APIs and their failure behavior |
| Separate native and device HAL implementations | Board, display, touch, sensors, power, audio, and storage drivers |
| `src/ui/` screen modules and shared widgets | UX, screens, layout, geometry, theme, and controls |
| `tools/qa_native.ps1` deterministic regression workflow | Scenarios, expected invariants, screenshot names, and baselines |
| Explicit, validated serialization pattern | State model, save format/version, migration and recovery policy |
| Asset compiler pattern in `tools/` | Asset dimensions, color formats, codecs, licenses, and flash budgets |
| `docs/` structure and agent documentation | Product-specific architecture, setup, safety rules, and instructions |

Do not transplant `src/game/` unchanged unless the new project is actually this
pet game. Review `assets/raw/`, generated assets, screenshots, and all external
references for licensing and attribution before reusing them.

## Clean-copy checklist

When creating a fresh repository from this project:

1. Create a new repository from the desired revision or copy the maintained
   source tree.
2. **Do not copy** `.pio/` or downloaded dependency/build output.
3. **Do not copy** `sim_save.json` or any other local player/runtime state.
4. Treat `qa_screenshots/` as product-specific expected output: replace it with
   the new project's reviewed baselines.
5. Treat `assets/raw/` and `src/assets/` as licensed application content:
   replace or explicitly approve the media and regenerate C++ data.
6. Treat `reference/` as optional research/vendor material, not required source.
   The existing folder is ignored by `.gitignore`; fetch only references you
   actually need and preserve their license/notice files.
7. Review `.vscode/` settings and any absolute toolchain paths for the new
   developer machine.
8. Rename the app, UI labels, namespace/comments, serial prefix, save
   namespace/keys, and native save filename. Make these names consistent before
   the first user test.
9. Define the new target's display shape/resolution, touch mapping, controls,
   RAM/flash/PSRAM budget, power behavior, and asset budget.
10. Update `platformio.ini`, both LVGL configurations, build filters, and
    hardware instructions for the chosen board.
11. Define a new save schema and recovery/migration behavior before shipping
    persistent data.
12. Run native build and QA, visually review the new screenshots, then build
    the hardware environment. Flash only when the physical board is available.
13. Initialize version control in the new project, review ignored/runtime files,
    and commit only its source, docs, approved media, and reviewed references.

## Expected adaptation order

1. **Write the product contract:** app purpose, target board, display/input,
   primary interactions, persistence, offline behavior, and safety constraints.
2. **Port the hardware shell:** compile the device environment and verify
   display, touch, buttons, storage, audio/haptics, sensors, and battery reads.
3. **Build the native shell:** confirm the simulator can launch and its HAL
   conforms to the same contract.
4. **Replace application logic:** define state/actions/events and deterministic
   tests before adding the full UI.
5. **Replace UI/theme/assets:** preserve screen modularity and verify the
   display's real geometry and safe zone.
6. **Establish QA:** add focused state/save tests and capture reviewed,
   deterministic screenshot baselines.
7. **Measure on hardware:** profile memory/performance; measure power only
   using repeatable device runs.
8. **Replace docs and agent rules:** remove inherited instructions that no
   longer match the target or application.

## Agent prompt for a fresh project

Use this as the first request after opening the new repository:

> Read `docs/NEW_PROJECT_TEMPLATE.md`, `docs/ARCHITECTURE.md`,
> `docs/DEVELOPMENT.md`, `AGENTS.md`, and `.github/copilot-instructions.md` in
> the template repository before editing. Treat them as a reference, not as
> permission to copy all files. First inspect the new project's target board,
> purpose, current tree, and existing work. Propose a mapping from reusable
> architecture to the new project, explicitly list StopWatch-specific
> assumptions and assets that must be replaced, and preserve the new project's
> uncommitted changes. Then implement only the agreed adaptation, keeping
> hardware access behind a HAL and the native build/test path working. Never
> copy `.pio/`, local save files, or unreviewed media. Build the native target
> and run its tests before any device build; do not flash without explicit
> authorization and confirmed hardware instructions.

## Source of hardware truth

For an actual M5Stack StopWatch target, read the current repository
`AGENTS.md`, `.github/copilot-instructions.md`, and
`.github/skills/m5stack-stopwatch/SKILL.md`. Keep the mandatory OPI PSRAM
setting, M5Unified/M5GFX integration, native-first workflow, and circular-screen
layout requirements. For any other product, replace these instructions rather
than carrying them forward as generic rules.
