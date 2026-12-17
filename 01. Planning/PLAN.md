# PixelPocket Colour plan

The existing 2.0.0 implementation is in **03. Testing**. The current focus is
maintaining reproducible native and firmware checks while qualifying the watch
flows and triaging the December 2 source audit.

| Work | Requirements | Evidence and completion condition |
|---|---|---|
| Confirm gameplay, storage and controls | PPC-001, PPC-002, PPC-003 | Run native QA, reproduce priority game and input findings, and exercise the same owner flows on the watch. |
| Qualify device integrations | PPC-003, PPC-004 | Check cold boot, active and AOD transitions, motion, RTC, feedback, battery and USB transitions on the target. |
| Qualify the owner guide | PPC-005 | Confirm the printable card and browser setup against a production image, including RTC write results, reconnect and compatible serial frame handling (BUG-12, BUG-49). |
| Keep build evidence reproducible | PPC-006 | Record native, production and benchmark results for the same source revision. |

## Decisions

- Keep the native simulator and hardware firmware on the shared game/UI code,
  with platform-specific details in the existing HAL. Revisit the interface
  when device testing demonstrates a capability that cannot be represented
  correctly in both targets.
- Keep the repository's existing source, generated assets, fixtures and owner
  guide at their build and documentation paths. The stage documents link those
  entry points. Revisit paths if a build or distribution requirement justifies
  moving them.
- Retain the existing 2.0.0 software version for the project-structure
  migration. Revisit versioning with a user-visible behavior change or release.

Keep unresolved findings and next actions in the [issue register](../03.%20Testing/BUG_REPORT.md).

## PUB-001 · One release at a time

Use explicit manual preparation to keep public submissions independent from routine releases.
Revisit persistent activation only if the owner requests it. Preserve the separate hardware and publication decisions.
