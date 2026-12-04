---
name: stopwatch-project
description: Kick off or debug this M5Stack StopWatch app, move it between lifecycle stages, record verification evidence, or prepare its next release.
---

# StopWatch project workflow

1. Run `python tools/project.py status` from the repository root. Read the [requirements](../../../00.%20Requirements/REQUIREMENTS.md), the stage document named by the command, and the latest [test evidence](../../../03.%20Testing/TESTING.md).
2. Use stable requirement IDs to connect decisions, changes, and tests. Record decisions in the [plan](../../../01.%20Planning/PLAN.md) and unaccepted ideas in the [backlog](../../../01.%20Planning/IDEAS.md).
3. Follow the app's [development notes](../../../04.%20Documentation/DEVELOPMENT.md) and [skill inventory](../../../04.%20Documentation/SKILLS.md). Keep board-specific details, setup transports, and build targets in those notes. Preserve existing app behavior and keep owner instructions in sync.
4. Run `python tools/project.py verify --native-only` for host checks and `python tools/project.py verify` for the configured builds. Use the [test matrix](../../../03.%20Testing/TESTING.md) for manual steps that cannot run from a script. Record the revision, setup, command, and result. Distinguish compilation, simulation, and physical acceptance.
5. Open the [bug report](../../../03.%20Testing/BUG_REPORT.md) before reproducing a defect. Update the existing case and active index, attach evidence, and leave the next check.
6. Update `project-status.json` when the stage or focus changes. Use the app's [release checklist](../../../05.%20Go-Live/RELEASE.md) to choose a version and prepare artifacts. Inspect Git status before committing. Keep machine-local configuration, credentials, and generated output outside Git.
