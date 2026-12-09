---
name: design-stopwatch-layout
description: Design polished LVGL v9 layouts for the 468x468 CO5300 M5Stack StopWatch with circular chord clearance, RGB565A8 sprites, and zero overlap.
---

# Design a StopWatch Layout

- Native preview and hardware CO5300 both run at **`468 × 468`** centered at `(234, 234)` with `LV_RADIUS_CIRCLE` + `clip_corner = true`.
- Keep interactive widgets inside the `330 × 330` safe zone (`kCornerPad = 69`) and radial dock buttons `>= 44 px` with clear inter-button gaps.
- Keep curved outer `lv_arc` gauges along `kArcSize = 460` (`kXpStart = 142..218`, `kCareStart = 322..38` bottom-up).
- Use `RGB565` for opaque backdrops (`234→468` integer 2x upscale) and planar `RGB565A8` for transparent portraits, icons (`LV_IMAGE_ALIGN_STRETCH` when scaled), and the `128×128` pet sprite.
- Use `StageRenderCache` + `set_label_text_if_changed()` so idle frames trigger zero LVGL invalidations.
