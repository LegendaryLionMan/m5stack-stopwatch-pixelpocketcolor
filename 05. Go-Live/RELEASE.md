# PixelPocket Colour release checklist

Current product version **2.1.0** is recorded in the [changelog](../CHANGELOG.md).
The independent save schema is defined by `kSaveVersion` in
[game_types.h](../02.%20Implementation/firmware/src/game/game_types.h).

- [ ] Select the release revision and version. Update the changelog for accepted
  behavior and ensure release metadata agrees.
- [ ] Run `python tools/project.py verify` for Windows simulator save/storage,
  icon and fixed-seed screen checks and production and benchmark builds.
- [ ] Record cold boot, button and touch flows, AOD and battery/USB transitions,
  RTC, audio/haptics, motion, and save retention on the target hardware.
- [ ] Check printed QRC controls and run the production browser setup flow,
  including disconnect, reconnect and clock synchronization.
- [ ] Resolve or document release-impacting items from the
  [issue register](../03.%20Testing/BUG_REPORT.md) and record the qualification
  revision in the [testing matrix](../03.%20Testing/TESTING.md).
- [ ] Review license, media provenance, Git author, remote and project visibility.
- [ ] Prepare artifacts from the production `m5stack-stopwatch` environment and
  record SHA-256 checksums, target hardware, install and rollback instructions,
  and saved-data implications.
- [ ] Publish only when authorized. Record the tag, artifact names and release URL.
