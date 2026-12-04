# PixelPocket Colour development

- [Development workflow](../docs/DEVELOPMENT.md) covers prerequisites, simulator,
  production/benchmark builds, native QA, assets, and serial profiling.
- [Architecture](../docs/ARCHITECTURE.md) describes module and dependency boundaries,
  save storage, and hardware invariants.
- [M5Stack ecosystem references](M5STACK-ECOSYSTEM.md) link upstream board,
  library and tooling documentation.
- [Native QA and device verification](../03.%20Testing/TESTING.md) records commands
  and acceptance evidence.
- [Issue register](../03.%20Testing/BUG_REPORT.md) holds audit findings and retest status.
- [New-project guide](../docs/NEW_PROJECT_TEMPLATE.md) covers reuse of this product's layout.
- [Skill inventory](SKILLS.md) routes common development and hardware tasks.
- [Owner quick reference](../quick-reference.html) documents controls and browser setup.

The device build depends on the StopWatch's 8 MB OPI PSRAM configuration,
M5IOE1 panel rail bring-up before `M5.begin()`, and the 468 × 468 AMOLED
geometry. Keep ESP32 and Arduino dependencies in the adapter. Treat save-layout
changes as compatibility work and keep generated assets aligned with their
source media and tools.
