# PixelPocket Colour requirements

## PUB-001 · Optional sharing

After the first public stable release, the owner may prepare one release for five destinations.
Reject unpublished tags, private repositories, mismatched revisions and invalid firmware. Never cross-post automatically.

| ID | Requirement | Acceptance evidence |
|---|---|---|
| PPC-001 | Select and hatch one of ten pets, maintain its needs, and progress through the two Lv. 15 evolution branches and Lv. 100 Legend form. | Exercise deterministic care and progression in the simulator. Check egg selection, habitat and an evolution on the watch. |
| PPC-002 | Play Berry Catch, Pixel Timing Strike and Retro Memory. Record scores, coins and XP and restore the pet and records after restart. | Verify each game's input and scoring. Run save validation and backup recovery, then verify watch persistence across reboot. |
| PPC-003 | Fit essential status, navigation, and actions inside the 468 × 468 round AMOLED. Support touch and the two physical buttons, including navigation back to the habitat. | Compare native screenshots for regressions. Confirm touch, button gestures, and wake input on the watch. |
| PPC-004 | Use the watch's motion, RTC, speaker and haptics for supported game and clock interactions. Enter AOD and wake from battery operation while preserving USB communications when attached. | Exercise step and shake input, RTC retention, audio/haptics, AOD, battery boot and wake, and USB attach/detach. |
| PPC-005 | Provide an offline printable control guide and Chromium Web Serial setup for RTC sync, supported configuration, diagnostics and live telemetry. | Review the printed guide and check the browser against production firmware, including disconnect and reconnect. |
| PPC-006 | Provide repeatable Windows native QA and compile the production and benchmark firmware profiles. | Run the save/storage, deterministic screenshot and icon checks. Build both watch profiles separately. |

Use the [verification matrix](../03.%20Testing/TESTING.md) for current evidence and the
[issue register](../03.%20Testing/BUG_REPORT.md) for open gaps against these requirements.
