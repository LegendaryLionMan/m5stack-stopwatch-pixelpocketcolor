---
name: build-test-flash-stopwatch
description: Run deterministic native QA, ESP32-S3 production/bench builds, USB-C flash, and COM-port hardware benchmarks.
---

# Build, Test, and Flash the StopWatch

1. **Native QA & golden screenshot verification**:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\qa_native.ps1
   ```
   After inspecting visual changes in `qa_screenshots/*.png` at 1:1 scale, update goldens via `-UpdateReferences` and re-run without `-UpdateReferences` for determinism.
2. **Firmware build (`[env:m5stack-stopwatch]`, `[env:m5stack-stopwatch-bench]`)**:
   ```powershell
   pio run -e m5stack-stopwatch
   pio run -e m5stack-stopwatch-bench
   ```
3. **Upload & hardware benchmark**:
   Hold power button ~2s until internal green LED lights if needed, upload `-e m5stack-stopwatch-bench`, capture metrics with `python tools\bench_hw.py --port COM3`, then re-flash clean `-e m5stack-stopwatch`.
