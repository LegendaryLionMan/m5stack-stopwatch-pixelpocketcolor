# Projects Built with This Boilerplate

Registry of **public** M5Stack StopWatch C152 projects derived from or adopted into `LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate`.

> **Privacy policy**: Only **public** `m5stack-stopwatch-*` repositories are listed here. Private repositories are excluded by default and added only with explicit owner opt-in.

---

## Public StopWatch Showcase

| Project | Repository | Created From | Last Synced | Status | Preview / Banner |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Casio F-91W Smart Watch Face** | [LegendaryLionMan/m5stack-stopwatch-casio](https://github.com/LegendaryLionMan/m5stack-stopwatch-casio) | Pre-boilerplate | `adopted` (`v1.0.1` reference) | Adopted | ![Casio F-91W Banner](https://raw.githubusercontent.com/LegendaryLionMan/m5stack-stopwatch-casio/main/docs/header-banner.png) |
| **Bear Watch (Market Dashboard)** | [LegendaryLionMan/m5stack-stopwatch-bearwatch](https://github.com/LegendaryLionMan/m5stack-stopwatch-bearwatch) | Pre-boilerplate | `adopted` (pre-boilerplate reference) | Adopted | ![Bear Watch Banner](https://raw.githubusercontent.com/LegendaryLionMan/m5stack-stopwatch-bearwatch/main/docs/header-banner-trend.png) |
| **AMP Watch (Winamp Web Radio)** | [LegendaryLionMan/m5stack-stopwatch-radiowatch](https://github.com/LegendaryLionMan/m5stack-stopwatch-radiowatch) | Pre-boilerplate | `adopted` (`v1.0.0` reference) | Adopted | ![AMP Watch Banner](https://raw.githubusercontent.com/LegendaryLionMan/m5stack-stopwatch-radiowatch/main/04.%20Documentation/header-banner.png) |
| **PIXELPOCKET COLOUR (Virtual Pet)** | [LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor](https://github.com/LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor) | Pre-boilerplate | `v1.2.0` (`7e743ab`) | Adopted | ![PIXELPOCKET COLOUR Banner](https://raw.githubusercontent.com/LegendaryLionMan/m5stack-stopwatch-pixelpocketcolor/main/04.%20Documentation/header-banner.png) |

---

## Registering a New or Adopted Project

1. **New projects**: Initialize via GitHub **Use this template** + `python tools/project.py init "<Name>"` (or `python tools/project.py new "<Name>" <dest>`), which records `boilerplate` lineage in `project-status.json` automatically.
2. **Pre-boilerplate projects**: Run `python tools/project.py adopt --version 1.1.0` inside the project checkout to establish a baseline `boilerplate` block before using `upgrade --check` / `--plan` / `--apply`.
3. **Adding to this registry**: Open a PR adding your **public** repository row (name, GitHub URL, created-from version, last-synced version, banner URL, and status) to the table above and the `README.md` showcase gallery.
