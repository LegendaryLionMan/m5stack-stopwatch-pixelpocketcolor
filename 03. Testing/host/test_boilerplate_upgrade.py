import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import boilerplate_upgrade
import project

ROOT = Path(__file__).resolve().parents[2]


def _git(cwd: Path, *args: str) -> str:
    return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()


def _commit_all(repo: Path, message: str) -> str:
    _git(repo, "add", "-A")
    _git(repo, "commit", "-m", message, "--quiet")
    return _git(repo, "rev-parse", "HEAD")


class BoilerplateUpgradeTests(unittest.TestCase):
    def test_semver_parsing_and_comparison(self):
        self.assertEqual(boilerplate_upgrade.parse_semver("v1.2.3"), (1, 2, 3))
        self.assertEqual(boilerplate_upgrade.normalize_version("v01.02.03"), "1.2.3")
        self.assertEqual(boilerplate_upgrade.compare_semver("1.0.1", "v1.1.0"), -1)
        self.assertEqual(boilerplate_upgrade.compare_semver("v1.1.0", "1.1.0"), 0)
        self.assertEqual(boilerplate_upgrade.compare_semver("2.0.0", "1.9.9"), 1)
        with self.assertRaises(ValueError):
            boilerplate_upgrade.parse_semver("1.2")

    def test_manifest_classification_and_precedence(self):
        manifest = boilerplate_upgrade.load_manifest(ROOT)
        self.assertEqual(boilerplate_upgrade.classify_path("tools/project.py", manifest), "managed")
        self.assertEqual(boilerplate_upgrade.classify_path("03. Testing/host/test_hygiene.py", manifest), "managed")
        self.assertEqual(boilerplate_upgrade.classify_path(".agents/skills/boilerplate-upgrade/SKILL.md", manifest), "managed")
        self.assertEqual(boilerplate_upgrade.classify_path("README.md", manifest), "merge")
        self.assertEqual(boilerplate_upgrade.classify_path("companion/index.html", manifest), "merge")
        self.assertEqual(boilerplate_upgrade.classify_path("tools/branding.json", manifest), "project_owned")
        self.assertEqual(boilerplate_upgrade.classify_path("02. Implementation/firmware/src/main.cpp", manifest), "project_owned")
        self.assertEqual(boilerplate_upgrade.classify_path("qa_screenshots/01_watch_idle.png", manifest), "project_owned")
        self.assertEqual(boilerplate_upgrade.classify_path("custom/notes.txt", manifest), "unclassified")

    def test_parse_changelog_between_versions(self):
        changelog = """# Changelog

## [v1.2.0] - 2026-12-20

### Added
- Feature Z

### Upgrade notes for derived projects
- Run `python tools/project.py check`

## [v1.1.0] - 2026-12-09

### Added
- Feature Y

### Upgrade notes for derived projects
- Run `python tools/render_branding.py`

## [v1.0.1] - 2026-12-04

### Added
- Initial release
"""
        entries = boilerplate_upgrade.parse_changelog_between(changelog, "1.0.1", "1.2.0")
        self.assertEqual([e["version"] for e in entries], ["1.2.0", "1.1.0"])
        self.assertIn("python tools/project.py check", entries[0]["upgrade_notes"])
        self.assertIn("python tools/render_branding.py", entries[1]["upgrade_notes"])

    def test_adopt_records_lineage(self):
        with tempfile.TemporaryDirectory() as tmp:
            proj = Path(tmp) / "adopted-watch"
            proj.mkdir()
            status = {
                "name": "Casio Adopt Test",
                "kind": "project",
                "stage": "05",
                "focus": "Shipped",
                "template_revision": "a" * 40,
            }
            (proj / "project-status.json").write_text(json.dumps(status), encoding="utf-8")
            rev = "b" * 40
            lineage = boilerplate_upgrade.adopt_boilerplate(proj, "1.1.0", revision=rev)
            self.assertEqual(lineage["version"], "1.1.0")
            self.assertEqual(lineage["revision"], rev)
            saved = project.read_status(proj)
            self.assertEqual(saved["boilerplate"]["version"], "1.1.0")
            self.assertEqual(saved["template_revision"], rev)

    def test_simulated_three_way_upgrade_between_local_tags(self):
        manifest = boilerplate_upgrade.load_manifest(ROOT)
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            upstream = tmp_path / "upstream"
            bare = tmp_path / "upstream.git"
            derived = tmp_path / "derived"
            upstream.mkdir()
            _git(upstream, "init", "-b", "main")
            _git(upstream, "config", "user.email", "test@example.com")
            _git(upstream, "config", "user.name", "Test")

            (upstream / "tools").mkdir()
            (upstream / "02. Implementation" / "firmware").mkdir(parents=True)
            (upstream / "tools" / "boilerplate-manifest.json").write_text(
                json.dumps(manifest), encoding="utf-8"
            )
            (upstream / "tools" / "project.py").write_text("# v1.0.0\n", encoding="utf-8")
            (upstream / "README.md").write_text("# Boilerplate\n\nIntro\n\n## Custom\n", encoding="utf-8")
            (upstream / "02. Implementation" / "firmware" / "app.cpp").write_text("// template\n", encoding="utf-8")
            (upstream / "CHANGELOG.md").write_text("## [v1.0.0] - 2026-12-01\n- Init\n", encoding="utf-8")
            rev_v100 = _commit_all(upstream, "v1.0.0")
            _git(upstream, "tag", "-a", "v1.0.0", "-m", "v1.0.0")

            # Fork derived project at v1.0.0 with project-owned edits and a merge-zone edit
            shutil.copytree(upstream, derived)
            _git(derived, "config", "user.email", "test@example.com")
            _git(derived, "config", "user.name", "Test")
            (derived / "project-status.json").write_text(
                json.dumps({
                    "name": "Derived Watch",
                    "kind": "project",
                    "stage": "02",
                    "focus": "Build dial",
                    "template_revision": rev_v100,
                    "boilerplate": {
                        "repo": boilerplate_upgrade.DEFAULT_REPO,
                        "version": "1.0.0",
                        "revision": rev_v100,
                        "synced_at": "2026-12-01",
                    },
                }),
                encoding="utf-8",
            )
            (derived / "02. Implementation" / "firmware" / "app.cpp").write_text("// custom watch app\n", encoding="utf-8")
            (derived / "README.md").write_text("# Derived Watch\n\nIntro\n\n## Custom\nMy notes.\n", encoding="utf-8")
            _commit_all(derived, "init derived")

            # Advance upstream to v1.1.0 touching managed, merge, and project_owned files
            (upstream / "tools" / "project.py").write_text("# v1.1.0\n", encoding="utf-8")
            (upstream / "README.md").write_text("# Boilerplate\n\nIntro v1.1.0\n\n## Custom\n", encoding="utf-8")
            (upstream / "02. Implementation" / "firmware" / "app.cpp").write_text("// upstream rewrite\n", encoding="utf-8")
            (upstream / "CHANGELOG.md").write_text(
                "## [v1.1.0] - 2026-12-09\n\n### Added\n- Tooling\n\n### Upgrade notes for derived projects\n- Verify host checks\n\n"
                "## [v1.0.0] - 2026-12-01\n- Init\n",
                encoding="utf-8",
            )
            rev_v110 = _commit_all(upstream, "v1.1.0")
            _git(upstream, "tag", "-a", "v1.1.0", "-m", "v1.1.0")
            _git(tmp_path, "clone", "--bare", str(upstream), str(bare))

            remote_url = bare.as_uri()
            info = boilerplate_upgrade.get_version_info(derived, remote_url=remote_url)
            self.assertEqual(info["status"], "update-available")
            self.assertEqual(info["latest_version"], "1.1.0")

            check_res = boilerplate_upgrade.upgrade_check(derived, remote_url=remote_url)
            self.assertEqual(len(check_res["entries"]), 1)
            self.assertIn("Verify host checks", check_res["entries"][0]["upgrade_notes"])

            plan_res = boilerplate_upgrade.upgrade_plan(derived, remote_url=remote_url)
            managed_paths = {i["path"] for i in plan_res["changes"]["managed"]}
            owned_paths = {i["path"] for i in plan_res["changes"]["project_owned"]}
            self.assertIn("tools/project.py", managed_paths)
            self.assertIn("02. Implementation/firmware/app.cpp", owned_paths)

            apply_res = boilerplate_upgrade.upgrade_apply(derived, remote_url=remote_url)
            self.assertEqual(apply_res["conflicts"], [])
            self.assertEqual(_git(derived, "branch", "--show-current"), "chore/boilerplate-upgrade-v1.1.0")
            self.assertEqual((derived / "tools" / "project.py").read_text(encoding="utf-8"), "# v1.1.0\n")
            self.assertEqual(
                (derived / "02. Implementation" / "firmware" / "app.cpp").read_text(encoding="utf-8"),
                "// custom watch app\n",
            )
            readme_after = (derived / "README.md").read_text(encoding="utf-8")
            self.assertIn("Intro v1.1.0", readme_after)
            self.assertIn("My notes.", readme_after)

            updated_status = project.read_status(derived)
            self.assertEqual(updated_status["boilerplate"]["version"], "1.1.0")
            self.assertEqual(updated_status["boilerplate"]["revision"], rev_v110)

    def test_init_project_in_place_without_banner_render(self):
        with tempfile.TemporaryDirectory() as tmp:
            checkout = Path(tmp) / "template-copy"
            _git(ROOT, "clone", "--quiet", str(ROOT), str(checkout))
            # Overlay current working files needed before commit so init operates on the latest tree.
            for rel in (
                "tools/project.py",
                "tools/branding.json",
                "tools/render_branding.py",
                "tools/qa_capture.py",
                "tools/boilerplate_upgrade.py",
                "tools/boilerplate-manifest.json",
                "tools/bench_hw.py",
                "tools/release_package.py",
                "README.md",
                "04. Documentation/header-banner.png",
                "04. Documentation/USER_MANUAL.md",
                "04. Documentation/PROJECTS.md",
                "04. Documentation/BOILERPLATE-UPGRADES.md",
                "04. Documentation/HARDWARE-PLAYBOOK.md",
                ".github/release.yml",
                ".github/dependabot.yml",
                ".github/workflows/release.yml",
                ".github/workflows/pages.yml",
                "03. Testing/host/test_hygiene.py",
                "03. Testing/host/test_boilerplate_upgrade.py",
            ):
                src = ROOT / rel
                dst = checkout / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)
            for skill in (
                "stopwatch-project",
                "maintain-project-docs",
                "boilerplate-upgrade",
                "stopwatch-quick-reference",
                "stopwatch-device-bringup",
                "stopwatch-power-telemetry",
                "stopwatch-ui-layout",
                "stopwatch-sensors-audio",
                "stopwatch-storage-safemode",
            ):
                for root_dir in (".agents/skills", ".github/skills"):
                    dst = checkout / root_dir / skill / "SKILL.md"
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(ROOT / root_dir / skill / "SKILL.md", dst)

            project.init_project("Solar Timer", skip_banner=True, force=True, root=checkout)
            state = project.read_status(checkout)
            self.assertEqual(state["kind"], "project")
            self.assertEqual(state["name"], "Solar Timer")
            self.assertEqual(state["stage"], "00")
            self.assertEqual(state["boilerplate"]["repo"], boilerplate_upgrade.DEFAULT_REPO)
            branding = json.loads((checkout / "tools" / "branding.json").read_text(encoding="utf-8"))
            self.assertEqual(branding["version"], "0.1.0")
            self.assertEqual(branding["title_white"], "SOLAR")
            self.assertEqual(branding["title_gold"], "TIMER")
            readme = (checkout / "README.md").read_text(encoding="utf-8")
            self.assertIn("release-v0.1.0-", readme)
            self.assertIn('<h1 align="center">Solar Timer</h1>', readme)
            gh_topics = (branding.get("github") or {}).get("topics") or []
            self.assertIn("m5stack-stopwatch", gh_topics)
            self.assertNotIn("boilerplate", gh_topics)
            self.assertNotIn("template", gh_topics)

    def test_sync_github_metadata_dry_run_validates_topics(self):
        plan = project.sync_github_metadata(ROOT, repo="LegendaryLionMan/demo-watch", dry_run=True)
        self.assertEqual(plan["repo"], "LegendaryLionMan/demo-watch")
        self.assertIn("m5stack-stopwatch", plan["topics"])
        self.assertIn("--delete-branch-on-merge", plan["command"])
        with self.assertRaises(ValueError):
            project.validate_github_topics(["Invalid Space"])
