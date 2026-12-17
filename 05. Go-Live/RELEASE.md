# GitHub and release checklist

## 0. One-Time GitHub Setup (`RELEASE_TOKEN` & Security)

- Add the fine-grained personal access token secret **`RELEASE_TOKEN`** (Contents, Pull requests, and Workflows: read and write) in **Settings → Secrets and variables → Actions** (or `gh secret set RELEASE_TOKEN`) so `auto-release.yml` opens `release/vX.Y.Z` pull requests whose checks run automatically. Never paste or ask for the token in chat.
- Enable **Dependabot alerts**, **Dependabot security updates**, **Secret scanning**, **Push protection**, and **CodeQL** across the repo via `python tools/project.py sync-github --enable-discussions --enable-security --protect-main`.

## Repository setup

- [ ] Confirm the Git author, default branch, repository name, owner, and visibility.
- [ ] Review tracked files, local config exclusions, `python tools/security_audit.py` (0 findings), `python tools/security_gate.py --profile stopwatch --offline --fail-on high`, and `.agents/skills/` ↔ `.github/skills/` parity.
- [ ] Confirm the license: default `LICENSE` is MIT; if the project uses another license or third-party notices, explicitly state it and replace `LICENSE` before public distribution.
- [ ] Attach the selected GitHub remote, verify visibility and push targets, and use the [Git workflow](../04.%20Documentation/GIT-WORKFLOW.md). Protect `main` by requiring pull requests and the `merge-ready` check.
- [ ] Open a PR with changes described under `## [Unreleased]` in `CHANGELOG.md` (with `### Upgrade notes for derived projects` on the boilerplate). Do **not** manually bump versions, push tags, or run `gh release create` — `verify.yml` enforces `tools/auto_release.py guard`.

## Release on Merge & Blocking Security Gate

```mermaid
flowchart LR
  PR["Pull Request merged to main<br/>(CHANGELOG Unreleased)"] --> Auto["auto-release.yml<br/>(1-4 PRs: patch · 5+: minor)"]
  Auto --> RelPR["Open & verify release/vX.Y.Z PR<br/>(tag on merge commit)"]
  RelPR --> TagGate["release.yml: verify-tag<br/>(tag SHA == event SHA)"]
  TagGate --> SecGate["security-scan.yml<br/>(commit_sha pinned + SBOM)"]
  SecGate --> Pack["package-firmware + Publish<br/>(firmware · SHA256SUMS · SLSA)"]
  Pack --> Pages["pages.yml Owner Hub deploy"]
```

**Equivalent written flow:**
1. Merge a verified pull request with changes recorded under `## [Unreleased]` in `CHANGELOG.md`.
2. `.github/workflows/auto-release.yml` computes the SemVer bump (`1–4` PRs → patch, `5+` → minor, manual `major`), opens `release/vX.Y.Z`, waits for required checks, merges, and tags the merge commit.
3. `.github/workflows/release.yml` runs `verify-tag` (verifying `tag_sha == github.sha`), invokes the reusable `security-scan.yml` gate (exporting verified `commit_sha`, `SECURITY-REPORT-<tag>.md`, and CycloneDX `sbom-<tag>.cdx.json`), builds and checks all firmware budgets, attests provenance, publishes the GitHub Release, and dispatches `pages.yml`.

## Install vs. Data-Preserving Update (`Fresh Install` vs. `OTA Update`)

> [!WARNING]
> **Saved NVS Warning (`0x9000–0xDFFF`):** Running **Browser Web Flashing** or flashing a **`*-merged.bin`** image from `0x0000` is a **Fresh Install**. It overwrites saved watch settings (including saved brightness). **Stop** before proceeding if you must preserve settings on an already-configured watch.

```mermaid
flowchart TD
  Start["Choose install path"] --> NeedKeep{"Preserve saved NVS<br/>(0x9000-0xDFFF)?"}
  NeedKeep -- "No (blank or wipe OK)" --> Fresh["Fresh Install:<br/>Owner Hub Web Flasher or *-merged.bin at 0x0000"]
  NeedKeep -- "Yes (keep brightness/settings)" --> C1{"1. Installed firmware replies to SW1 hello?"}
  C1 -- "No" --> Stop["STOP — Do not auto-erase or run Fresh Install;<br/>capture serial state or ask owner before wiping NVS"]
  C1 -- "Yes" --> C2{"2. Requested image is app-only *-firmware.bin<br/>with matching release-metadata.json?"}
  C2 -- "No" --> Stop
  C2 -- "Yes" --> C3{"3. esptool read_flash confirms<br/>valid partition table & otadata?"}
  C3 -- "No" --> Stop
  C3 -- "Yes" --> Update["Run flash_update.py (--dry-run first, then write inactive OTA slot)"]
```

**Required steps & written equivalent:**
1. **Decide whether saved settings must survive.**
   - **Fresh Install (erases NVS `0x9000–0xDFFF`):** Use Browser Web Flashing (`*-merged.bin` at `0x0000`) only when NVS reset is acceptable.
   - **Update (preserves NVS):** Distinguish the **installed firmware** currently on the watch from the **requested image** you want to install, and verify all 4 prerequisites below:
     1. Installed firmware answers an `SW1 hello` command over USB serial (`setup` / `setup-ap` or compatible `SW1` app).
     2. Requested image is an app-only `*-firmware.bin` binary (never `*-merged.bin`).
     3. `release-metadata.json` matches the requested profile, family, version, and SHA-256.
     4. `partitions.bin` and `otadata` on the watch identify a valid active slot (`app0` or `app1`) with zero overlap against `nvs`.
2. **Preview with `--dry-run` (still contacts the watch).**
   - Connect the watch over USB-C and run `python tools/flash_update.py --port <PORT> --package <profile-firmware.bin> --metadata release-metadata.json --profile <profile> --dry-run`.
   - Expected result: `SW1 hello` succeeds, `esptool read_flash` reads partition/`otadata`, and JSON prints target slot/sectors without writing flash.
3. **Run the update or stop cleanly on failure.**
   - If every dry-run check passes, re-run without `--dry-run` to write the inactive OTA slot and advance `otadata`.
   - **If any check fails, stop.** Do **not** direct the owner to an automatic Fresh Install or full erase as a fallback unless they explicitly confirm NVS erasure.

## Firmware distribution

- [ ] Record the commit, PlatformIO environment, board revisions tested (`C152` vs. `C152-V11`), and verification results (`observed` vs. `pending`).
- [ ] Confirm cold boot, input, upload recovery, and any power or data migration behavior required for this release.
- [ ] Verify the HTML quick reference matches the shipped controls, separates USB setup (`setup` and `setup-ap`) from Watch Hotspot (`setup-ap` only), and passes `python tools/check_owner_card.py` (`TPL-003`, `TPL-012`).
- [ ] Verify packaged owner artwork (`header-banner.png`, `qa_screenshots/*.png`) belongs to this product (`python tools/qa_capture.py --skip-dials` preserves authentic LVGL `01..03` dial renders) and `04. Documentation/firmware-selector.html` matches shipped profiles (`TPL-013`).
- [ ] Run `python tools/check_documentation.py` (blocking) and `python tools/check_documentation.py --advisory` (`TPL-014`).
- [ ] For any optional profile in the release, log its source and dependency versions, the fresh-project build, relevant browser or fixture results, and physical acceptance evidence. Mark profiles with outstanding physical checks as pending.
- [ ] Confirm install/update instructions put the Fresh Install NVS-erase warning (`0x9000–0xDFFF`) before any install action and keep `--dry-run` contact + 4 OTA update prerequisites explicit.
- [ ] Sync GitHub metadata (`python tools/project.py sync-github --protect-main --enable-discussions --enable-security`) from `tools/branding.json` and enable GitHub Pages if shipping the Owner Hub.

Release creation, checksums, SBOMs, and provenance attestations are automated on merge; never manually push version bumps or tags inside pull requests.

## Optional step after a public release

If the owner requests distribution drafts, follow [PUB-001](../04.%20Documentation/PUBLICATION.md).
Run once for the selected release. This step never blocks GitHub release automation.
