---
name: maintain-stopwatch-docs
description: Keep README.md, AGENTS.md, .github/copilot-instructions.md, quick-reference.html, CHANGELOG.md, and skills aligned with code changes.
---

# Automatic StopWatch Documentation Sync

When code, UI layout, button mapping, NVS settings, or hardware telemetry changes:
1. Re-run `tools\qa_native.ps1` and verify updated `qa_screenshots/*.png` frames.
2. Update `AGENTS.md` and `.github/copilot-instructions.md` identically.
3. Update `quick-reference.html` Tab 1 (wearer-friendly plain English, zero dev jargon) and Tab 2/3 `@JSON:` handlers if controls or telemetry keys changed.
4. Keep `README.md`, `docs/`, `CHANGELOG.md`, and matching `.github/skills/` accurate to verified code.
