"""Local project status, verification, and template generation."""

import argparse
from datetime import date
from functools import partial
import gzip
import html
from html.parser import HTMLParser
import importlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import boilerplate_upgrade  # noqa: E402
import render_branding  # noqa: E402
STATUS_FILE = "project-status.json"
BUG_REPORT = "03. Testing/BUG_REPORT.md"
BUG_LOG_MARKER = "<!-- project-bug-log -->"
EMPTY_BUG_LOG = """

## Active findings

| ID | Title | Severity | Status | Next action |
| --- | --- | --- | --- | --- |

## Finding details

## Debug sessions
"""
TESTING_REPORT = "03. Testing/TESTING.md"
EVIDENCE_LOG_MARKER = "<!-- project-evidence-log -->"
EMPTY_EVIDENCE_LOG = """

## Project evidence

For a new app, log evidence here for that app’s own revision.

| Date | Scope | Result |
| --- | --- | --- |
"""
STAGES = {
    "00": "00. Requirements/REQUIREMENTS.md",
    "01": "01. Planning/PLAN.md",
    "02": "02. Implementation/README.md",
    "03": "03. Testing/TESTING.md",
    "04": "04. Documentation/DEVELOPMENT.md",
    "05": "05. Go-Live/RELEASE.md",
}
MODULE_TARGETS = {
    "lvgl": "m5stack-stopwatch-lvgl",
    "power": "m5stack-stopwatch-power",
    "setup": "m5stack-stopwatch-setup",
    "setup-ap": "m5stack-stopwatch-setup-ap",
}
FIRMWARE = "02. Implementation/firmware"
HOST_TESTS = "03. Testing/host"


class QuickReference(HTMLParser):
    def __init__(self):
        super().__init__()
        self.sections = set()
        self.references = []

    def handle_starttag(self, tag, attrs):
        attributes = dict(attrs)
        if tag == "h2" and attributes.get("id"):
            self.sections.add(attributes["id"])
        if tag in {"a", "img", "link", "script"}:
            attribute = "href" if tag in {"a", "link"} else "src"
            if attributes.get(attribute):
                self.references.append((tag, attributes[attribute]))


def check_owner_card(root):
    card = QuickReference()
    card.feed((root / "quick-reference.html").read_text(encoding="utf-8"))
    if not {"controls", "usb"}.issubset(card.sections):
        raise ValueError("The owner card needs controls and USB diagnostics sections.")
    for tag, reference in card.references:
        link = urlsplit(reference)
        if link.scheme or link.netloc:
            if tag != "a":
                raise ValueError(f"The owner card needs a local asset for offline use: {reference}")
        elif link.path and not (root / unquote(link.path)).is_file():
            raise ValueError(f"Broken owner card reference: {reference}")


def read_status(root):
    state = json.loads((root / STATUS_FILE).read_text(encoding="utf-8"))
    if (
        not isinstance(state, dict)
        or state.get("kind") not in ("template", "project")
        or not isinstance(state.get("stage"), str)
        or state["stage"] not in STAGES
        or any(
            not isinstance(state.get(key), str) or not state[key].strip()
            for key in ("name", "focus")
        )
    ):
        raise ValueError(f"Invalid project fields in {STATUS_FILE}.")
    if state["kind"] == "project":
        lineage = state.get("boilerplate")
        rev_candidates = [state.get("template_revision")]
        if lineage is not None:
            if not isinstance(lineage, dict):
                raise ValueError(f"Invalid 'boilerplate' block in {STATUS_FILE}.")
            for key in ("repo", "version", "revision", "synced_at"):
                if not isinstance(lineage.get(key), str) or not lineage[key].strip():
                    raise ValueError(f"Missing boilerplate.{key} in {STATUS_FILE}.")
            boilerplate_upgrade.parse_semver(lineage["version"])
            rev_candidates.append(lineage.get("revision"))
        valid_revs = [
            r for r in rev_candidates
            if isinstance(r, str) and re.fullmatch(r"[a-f0-9]{40}|[a-f0-9]{64}", r)
        ]
        if not valid_revs:
            raise ValueError(f"Record the full template revision in {STATUS_FILE}.")
    return state


def write_status(root, state):
    contents = json.dumps(state, indent=2, ensure_ascii=False) + "\n"
    with tempfile.TemporaryDirectory(dir=root) as directory:
        temporary = Path(directory) / STATUS_FILE
        temporary.write_text(contents, encoding="utf-8", newline="\n")
        temporary.replace(root / STATUS_FILE)


def check_skills_parity(root):
    agents_dir = root / ".agents/skills"
    github_dir = root / ".github/skills"
    if not agents_dir.is_dir() or not github_dir.is_dir():
        raise ValueError("Both .agents/skills and .github/skills directories are required.")
    agent_skills = sorted(p.name for p in agents_dir.iterdir() if p.is_dir())
    github_skills = sorted(p.name for p in github_dir.iterdir() if p.is_dir())
    if not agent_skills:
        raise ValueError("No skills found under .agents/skills.")
    if agent_skills != github_skills:
        raise ValueError(
            f"Skill directory mismatch between .agents/skills ({agent_skills}) and .github/skills ({github_skills})."
        )
    for skill in agent_skills:
        agent_skill = agents_dir / skill / "SKILL.md"
        github_skill = github_dir / skill / "SKILL.md"
        if not agent_skill.is_file() or not github_skill.is_file():
            raise ValueError(f"Missing SKILL.md for skill '{skill}'.")
        if agent_skill.read_bytes() != github_skill.read_bytes():
            raise ValueError(f"Skill drift detected between .agents/skills and .github/skills for '{skill}'.")


# --- Derived-project extension (PixelPocket Color) ---------------------------
# A project adopted into the boilerplate keeps its own firmware instead of the
# template's timer/module sources.  Such a project lists its verification
# commands in project-status.json ("verification"), and the template-only
# firmware and companion-test files are not required.  Template checkouts and
# projects created with `init`/`new` (no "verification" list) are unaffected.
TEMPLATE_ONLY_PREFIXES = (f"{FIRMWARE}/", "03. Testing/companion/")


def uses_project_verification(state):
    return state.get("kind") == "project" and bool(state.get("verification"))


def project_checks(state):
    checks = state.get("verification")
    if not isinstance(checks, list) or not checks:
        raise ValueError(f"{STATUS_FILE} must list verification commands.")
    for entry in checks:
        if not isinstance(entry, dict) or entry.get("scope") not in ("host", "build"):
            raise ValueError("Each verification entry needs a host or build scope.")
        command = entry.get("command")
        if (not isinstance(entry.get("name"), str) or not entry["name"].strip()
                or not isinstance(command, list) or not command
                or not all(isinstance(part, str) and part for part in command)):
            raise ValueError("Each verification entry needs a name and command.")
    return checks


def _resolve_executable(name):
    found = shutil.which(name)
    if found:
        return found
    # Windows PowerShell is "powershell"; PowerShell 7 (Linux CI) is "pwsh".
    for alternative in {"powershell": ("pwsh",), "pwsh": ("powershell",),
                        "python": ("python3",), "python3": ("python",)}.get(name, ()):
        found = shutil.which(alternative)
        if found:
            return found
    if name in ("python", "python3"):
        return sys.executable
    raise ValueError(f"Install {name} and put it on PATH.")


def verify_project(state, native_only):
    check(ROOT)
    checks = [
        ("security audit", [sys.executable, "tools/security_audit.py"]),
        ("host tests", [sys.executable, "-B", "-m", "unittest", "discover", "-s", HOST_TESTS]),
    ]
    for entry in project_checks(state):
        if native_only and entry["scope"] == "build":
            continue
        checks.append((entry["name"], entry["command"]))
    failures = []
    for name, command in checks:
        try:
            run([_resolve_executable(command[0]), *command[1:]])
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            failures.append(name)
            print(f"Failed {name}: {error}", file=sys.stderr, flush=True)
    if failures:
        raise ValueError("Failed verification checks: " + ", ".join(failures))
# --- end of derived-project extension -----------------------------------------


def check(root):
    state = read_status(root)
    required = (
        "README.md",
        "AGENTS.md",
        "CLAUDE.md",
        "GEMINI.md",
        "CHANGELOG.md",
        "LICENSE",
        "SECURITY.md",
        ".editorconfig",
        "quick-reference.html",
        BUG_REPORT,
        "platformio.ini",
        "02. Implementation/MODULES.md",
        "04. Documentation/STRUCTURE-POLICY.md",
        "companion/index.html",
        "tools/embed_companion.py",
        "tools/check_owner_card.py",
        "tools/lvgl_sdl_flags.py",
        "tools/lvgl_replay.py",
        "tools/security_audit.py",
        "tools/branding.json",
        "tools/render_branding.py",
        "tools/qa_capture.py",
        "tools/boilerplate_upgrade.py",
        "tools/boilerplate-manifest.json",
        "tools/bench_hw.py",
        "tools/release_package.py",
        "04. Documentation/header-banner.png",
        "04. Documentation/USER_MANUAL.md",
        "04. Documentation/PROJECTS.md",
        "04. Documentation/BOILERPLATE-UPGRADES.md",
        "04. Documentation/HARDWARE-PLAYBOOK.md",
        "03. Testing/companion/package.json",
        "03. Testing/companion/package-lock.json",
        "03. Testing/companion/companion.test.cjs",
        f"{HOST_TESTS}/test_verification.py",
        f"{HOST_TESTS}/test_lvgl_replay.py",
        f"{HOST_TESTS}/test_hygiene.py",
        f"{HOST_TESTS}/test_boilerplate_upgrade.py",
        f"{FIRMWARE}/include/lv_conf.h",
        f"{FIRMWARE}/include/stopwatch_modules/lvgl/timer_view.h",
        *(f"{FIRMWARE}/include/stopwatch_modules/{module}.h" for module in ("display", "power", "setup", "setup_button")),
        *(f"{FIRMWARE}/src/modules/{source}.cpp" for source in (
            "display_view", "display_native", "display_esp32", "power", "setup",
        )),
        *(
            path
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
            )
            for path in (f".agents/skills/{skill}/SKILL.md", f".github/skills/{skill}/SKILL.md")
        ),
        ".github/copilot-instructions.md",
        ".github/CONTRIBUTING.md",
        ".github/release.yml",
        ".github/dependabot.yml",
        ".github/ISSUE_TEMPLATE/bug_report.md",
        ".github/ISSUE_TEMPLATE/feature_request.md",
        ".github/ISSUE_TEMPLATE/config.yml",
        ".github/workflows/verify.yml",
        ".github/workflows/release.yml",
        ".github/workflows/pages.yml",
        ".githooks/pre-push",
        "04. Documentation/GIT-WORKFLOW.md",
        *STAGES.values(),
    )
    if uses_project_verification(state):
        project_checks(state)
        required = tuple(item for item in required if not item.startswith(TEMPLATE_ONLY_PREFIXES))
    missing = [item for item in required if not (root / item).is_file()]
    if missing:
        raise ValueError("Missing project files: " + ", ".join(missing))
    check_owner_card(root)
    check_skills_parity(root)
    return state


def reset_bug_log(checkout):
    report = checkout / BUG_REPORT
    guidance, marker, _ = report.read_text(encoding="utf-8").partition(BUG_LOG_MARKER)
    if not marker:
        raise ValueError(f"Missing project bug log marker in {BUG_REPORT}.")
    report.write_text(guidance + marker + EMPTY_BUG_LOG, encoding="utf-8", newline="\n")


def reset_testing_log(checkout):
    testing = checkout / TESTING_REPORT
    guidance, marker, _ = testing.read_text(encoding="utf-8").partition(EVIDENCE_LOG_MARKER)
    if not marker:
        raise ValueError(f"Missing project evidence log marker in {TESTING_REPORT}.")
    testing.write_text(guidance + marker + EMPTY_EVIDENCE_LOG, encoding="utf-8", newline="\n")


def reset_changelog(checkout, name, revision, boilerplate_version="1.1.0"):
    today = date.today().isoformat()
    contents = "\n".join([
        "# Changelog",
        "",
        f"All notable changes to **{name}** are documented in this file.",
        "",
        "The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), "
        "and this project adheres to [Semantic Versioning](https://semver.org/).",
        "",
        f"## [v0.1.0] - {today}",
        "",
        "### Added",
        (
            f"- Initialized **{name}** from "
            f"`{boilerplate_upgrade.DEFAULT_REPO}` (`v{boilerplate_version}`, `{revision}`)."
        ),
        "- Default `LICENSE` is MIT; replace `LICENSE` and state the chosen license if distributing under different terms.",
        "",
    ])
    (checkout / "CHANGELOG.md").write_text(contents, encoding="utf-8", newline="\n")


def _split_banner_title(name: str) -> tuple[str, str]:
    words = [w for w in name.strip().split() if w]
    if len(words) >= 2:
        return " ".join(words[:-1]).upper(), words[-1].upper()
    return (words[0].upper() if words else "STOPWATCH"), ""


BOILERPLATE_ONLY_TOPICS = {"boilerplate", "template", "github-template", "ai-agents"}
_TOPIC_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,49}$")


def validate_github_topics(topics):
    if not isinstance(topics, list) or not topics:
        raise ValueError("tools/branding.json github.topics must be a non-empty list.")
    if len(topics) > 20:
        raise ValueError("GitHub allows at most 20 repository topics.")
    seen = set()
    cleaned = []
    for raw in topics:
        if not isinstance(raw, str) or not _TOPIC_RE.fullmatch(raw):
            raise ValueError(
                f"Invalid GitHub topic {raw!r}: use lowercase letters, digits, and hyphens (max 50 chars)."
            )
        if raw not in seen:
            seen.add(raw)
            cleaned.append(raw)
    return cleaned


def sync_github_metadata(
    root=ROOT,
    *,
    repo=None,
    dry_run=False,
    enable_delete_branch=True,
    enable_discussions=False,
):
    branding = render_branding.load_branding_config(Path(root) / "tools" / "branding.json")
    gh_cfg = branding.get("github") or {}
    description = str(gh_cfg.get("description") or "").strip()
    homepage = str(gh_cfg.get("homepage") or "").strip()
    topics = validate_github_topics(gh_cfg.get("topics") or [])
    if not description:
        raise ValueError("tools/branding.json github.description is required.")

    cmd = ["gh", "repo", "edit"]
    if repo:
        cmd.append(repo)
    cmd.extend(["--description", description])
    if homepage:
        cmd.extend(["--homepage", homepage])
    if enable_delete_branch:
        cmd.append("--delete-branch-on-merge")
    if enable_discussions:
        cmd.append("--enable-discussions")
    for topic in topics:
        cmd.extend(["--add-topic", topic])

    plan = {
        "repo": repo or "<current>",
        "description": description,
        "homepage": homepage,
        "topics": topics,
        "delete_branch_on_merge": enable_delete_branch,
        "enable_discussions": enable_discussions,
        "command": cmd,
    }
    if not dry_run:
        subprocess.run(cmd, cwd=root, check=True)
    return plan


def _reset_branding_and_readme(checkout: Path, name: str, *, skip_banner: bool = False) -> None:
    title_white, title_gold = _split_banner_title(name)
    branding_path = checkout / "tools" / "branding.json"
    cfg = render_branding.load_branding_config(branding_path)
    cfg["eyebrow"] = f"{name.upper()} · M5STACK STOPWATCH C152"
    cfg["title_white"] = title_white
    cfg["title_gold"] = title_gold
    cfg["subtitle"] = "M5Stack StopWatch C152 Application"
    cfg["description"] = (
        f"Custom ESP32-S3R8 StopWatch firmware, native tests, and offline setup companion for {name}."
    )
    cfg["version"] = "0.1.0"
    pills = list(cfg.get("pills") or [])
    if pills:
        pills[-1] = {"label": "v0.1.0 · MIT", "tone": pills[-1].get("tone", "gold")}
        cfg["pills"] = pills
    gh_cfg = dict(cfg.get("github") or {})
    base_topics = [t for t in (gh_cfg.get("topics") or []) if t not in BOILERPLATE_ONLY_TOPICS]
    if not base_topics:
        base_topics = ["m5stack", "m5stack-stopwatch", "esp32-s3", "lvgl", "platformio", "smartwatch"]
    gh_cfg["description"] = (
        f"{name} — M5Stack StopWatch C152 (ESP32-S3R8 · 468×468 AMOLED) firmware and offline setup companion."
    )
    gh_cfg["topics"] = base_topics
    gh_cfg["homepage"] = ""
    cfg["github"] = gh_cfg
    branding_path.write_text(json.dumps(cfg, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")

    readme_path = checkout / "README.md"
    if readme_path.is_file():
        readme = readme_path.read_text(encoding="utf-8")
        readme = re.sub(
            r'<h1 align="center">.*?</h1>',
            f'<h1 align="center">{html.escape(name)}</h1>',
            readme,
            count=1,
            flags=re.DOTALL,
        )
        readme = re.sub(r"release-v\d+\.\d+\.\d+-", "release-v0.1.0-", readme)
        readme = re.sub(r"Release v\d+\.\d+\.\d+", "Release v0.1.0", readme)
        readme = re.sub(r"/releases/tag/v\d+\.\d+\.\d+", "/releases/tag/v0.1.0", readme)
        readme = re.sub(r"\[`v\d+\.\d+\.\d+`\]", "[`v0.1.0`]", readme)
        readme_path.write_text(readme, encoding="utf-8", newline="\n")

    if not skip_banner:
        try:
            render_branding.render_banner(
                config_path=branding_path,
                out_path=checkout / "04. Documentation" / "header-banner.png",
            )
        except (ImportError, OSError, ValueError, subprocess.SubprocessError) as error:
            print(
                f"Warning: could not re-render header-banner.png ({error}). "
                "Run `python tools/render_branding.py` in an environment with Chrome/Edge or Playwright.",
                file=sys.stderr,
            )


def show_status(state):
    document = STAGES[state["stage"]]
    print(state["name"])
    print(f"Stage: {document.split('/')[0]}")
    print(f"Focus: {state['focus']}")
    print(f"Read: {document}")
    if isinstance(state.get("boilerplate"), dict):
        bp = state["boilerplate"]
        short_rev = str(bp.get("revision", ""))[:10]
        print(f"Boilerplate: {bp.get('repo')} v{bp.get('version')} ({short_rev}, synced {bp.get('synced_at')})")
    elif "template_revision" in state:
        print(f"Template revision: {state['template_revision']}")


def run(command):
    print("Running " + subprocess.list2cmdline([str(part) for part in command]), flush=True)
    subprocess.run(command, cwd=ROOT, check=True)


def build_folder():
    return Path(os.environ.get("PLATFORMIO_BUILD_DIR", ROOT / ".pio" / "build"))


def check_embedded_companion():
    header = build_folder() / MODULE_TARGETS["setup-ap"] / "stopwatch_companion_html.h"
    generated = header.read_text(encoding="utf-8")
    encoded = bytes(int(byte, 16) for byte in re.findall(r"\b0x([0-9a-f]{2})\b", generated))
    companion = (ROOT / "companion/index.html").read_text(encoding="utf-8")
    if gzip.decompress(encoded) != companion.encode("utf-8"):
        raise ValueError("The embedded setup page differs from the desktop companion.")
    print("The embedded setup page matches the desktop companion.")


def verify_lvgl_replay(pio, capture_dir=None):
    run([pio, "run", "-e", "native-lvgl"])
    program = "program.exe" if os.name == "nt" else "program"
    executable = build_folder() / "native-lvgl" / program
    if capture_dir is not None:
        target = Path(capture_dir).expanduser().resolve()
        target.mkdir(parents=True, exist_ok=True)
        run([sys.executable, "tools/lvgl_replay.py", executable, target])
        return
    with tempfile.TemporaryDirectory(prefix="stopwatch-lvgl-") as scratch:
        run([sys.executable, "tools/lvgl_replay.py", executable, scratch])


def verify_companion_browser():
    node = shutil.which("node")
    if not node:
        raise ValueError("Install Node.js to run the companion browser checks.")
    run([node, "--test", "03. Testing/companion/companion.test.cjs"])


def verify_firmware(pio, environment):
    run([pio, "run", "-e", environment])
    if environment == MODULE_TARGETS["setup-ap"]:
        check_embedded_companion()


def verify(native_only, modules, capture_dir=None):
    check(ROOT)
    pio = shutil.which("pio") or shutil.which("platformio")
    if not pio:
        raise ValueError("Install PlatformIO Core and put pio on PATH.")
    checks = [
        ("security audit", partial(run, [sys.executable, "tools/security_audit.py"])),
        ("verification workflow", partial(run, [sys.executable, "-B", "-m", "unittest", "discover", "-s", HOST_TESTS])),
        ("native timer tests", partial(run, [pio, "test", "-e", "native"])),
        ("native console demo", partial(run, [pio, "run", "-e", "native", "-t", "exec"])),
    ]
    if "lvgl" in modules:
        checks.append(("LVGL replay", partial(verify_lvgl_replay, pio, capture_dir)))
    if {"setup", "setup-ap"}.intersection(modules):
        checks.extend((
            ("owner card", partial(run, [sys.executable, "tools/check_owner_card.py"])),
            ("companion browser", verify_companion_browser),
        ))
    if not native_only:
        targets = ["m5stack-stopwatch"]
        targets.extend(target for module, target in MODULE_TARGETS.items() if module in modules)
        checks.extend((target, partial(verify_firmware, pio, target)) for target in targets)

    failures = []
    for name, check_one in checks:
        try:
            check_one()
        except (OSError, ValueError, subprocess.SubprocessError, EOFError) as error:
            failures.append(name)
            print(f"Failed {name}: {error}", file=sys.stderr, flush=True)
    if failures:
        raise ValueError("Failed verification checks: " + ", ".join(failures))


def _probe_command(command):
    try:
        proc = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=10, check=True)
        return proc.stdout.strip().splitlines()[0] if proc.stdout.strip() else "ok"
    except (OSError, subprocess.SubprocessError):
        return None


def doctor_report(root=ROOT):
    root = Path(root).resolve()
    layout_ok = True
    layout_error = None
    state = None
    try:
        state = check(root)
    except (OSError, ValueError) as error:
        layout_ok = False
        layout_error = str(error)

    security_audit = importlib.import_module("security_audit")
    findings = security_audit.scan_repo(root)

    hooks_path = None
    if (root / ".git").exists():
        try:
            hooks_path = subprocess.check_output(
                ["git", "config", "--local", "--get", "core.hooksPath"],
                cwd=root, text=True, stderr=subprocess.DEVNULL,
            ).strip()
        except subprocess.SubprocessError:
            hooks_path = None

    browser = None
    try:
        check_owner_card_mod = importlib.import_module("check_owner_card")
        browser = check_owner_card_mod.browser_path()
    except (ImportError, OSError, ValueError):
        browser = None

    pio = shutil.which("pio") or shutil.which("platformio")
    gxx = shutil.which("g++")
    pkg_config = shutil.which("pkg-config")
    sdl2_version = _probe_command([pkg_config, "--modversion", "sdl2"]) if pkg_config else None
    node = shutil.which("node")

    return {
        "root": str(root),
        "python": sys.version.split()[0],
        "git": _probe_command(["git", "--version"]),
        "hooks_path": hooks_path,
        "push_guard_active": hooks_path == ".githooks",
        "project_status": state,
        "layout_ok": layout_ok,
        "layout_error": layout_error,
        "security_audit_findings": len(findings),
        "toolchains": {
            "pio": pio,
            "g++": gxx,
            "pkg_config": pkg_config,
            "sdl2": sdl2_version,
            "node": node,
            "companion_node_modules": (root / "03. Testing/companion/node_modules").is_dir(),
            "browser": browser,
        },
    }


def print_doctor(report):
    print(f"StopWatch Doctor — {report['root']}")
    print(f"Python: {report['python']} | Git: {report['git'] or 'missing'}")
    hooks_value = report["hooks_path"] or "unset"
    guard_status = "enabled" if report["push_guard_active"] else f"not active ({hooks_value})"
    print(f"Push guard (.githooks): {guard_status}")
    if report["project_status"]:
        st = report["project_status"]
        print(f"Stage: {st['stage']} ({st['kind']}) — {st['focus']}")
    print(f"Layout & skill parity: {'OK' if report['layout_ok'] else 'FAILED: ' + str(report['layout_error'])}")
    print(f"Security audit: {report['security_audit_findings']} finding(s)")
    tools_info = report["toolchains"]
    print("Optional & firmware toolchains:")
    print(f"  pio: {'found' if tools_info['pio'] else 'missing (required for firmware/native C++ builds)'}")
    print(f"  g++: {'found' if tools_info['g++'] else 'missing (required for native tests/SDL preview)'}")
    print(f"  sdl2 (pkg-config): {tools_info['sdl2'] or 'missing (required for --module lvgl)'}")
    print(f"  node: {'found' if tools_info['node'] else 'missing (required for --module setup browser tests)'}")
    print(f"  companion node_modules: {'installed' if tools_info['companion_node_modules'] else 'not installed (run npm --prefix \"03. Testing/companion\" ci)'}")
    print(f"  Chrome/Edge: {'found' if tools_info['browser'] else 'missing (required for owner card & companion tests)'}")


def _boilerplate_version_for(root: Path) -> str:
    branding = root / "tools" / "branding.json"
    if branding.is_file():
        data = json.loads(branding.read_text(encoding="utf-8"))
        ver = data.get("version")
        if isinstance(ver, str) and ver.strip():
            return boilerplate_upgrade.normalize_version(ver)
    return "1.1.0"


def _initialize_project_tree(
    checkout: Path,
    name: str,
    revision: str,
    boilerplate_version: str,
    *,
    skip_banner: bool = False,
    init_git: bool = False,
) -> None:
    new_status = {
        "name": name,
        "kind": "project",
        "stage": "00",
        "focus": "Define the smallest user flow and its acceptance criteria.",
        "template_revision": revision,
        "boilerplate": {
            "repo": boilerplate_upgrade.DEFAULT_REPO,
            "version": boilerplate_version,
            "revision": revision,
            "synced_at": date.today().isoformat(),
        },
    }
    # Derived-project extension: re-initializing keeps the project's own checks.
    try:
        previous = read_status(checkout)
    except (OSError, ValueError):
        previous = {}
    if uses_project_verification(previous):
        new_status["verification"] = previous["verification"]
    write_status(checkout, new_status)
    reset_bug_log(checkout)
    reset_testing_log(checkout)
    reset_changelog(checkout, name, revision, boilerplate_version)
    _reset_branding_and_readme(checkout, name, skip_banner=skip_banner)
    check(checkout)
    if init_git:
        subprocess.run(["git", "init", "-b", "main"], cwd=checkout, check=True)
    hook = checkout / ".githooks/pre-push"
    hook.chmod(hook.stat().st_mode | 0o111)
    if (checkout / ".git").exists():
        subprocess.run(["git", "config", "--local", "core.hooksPath", ".githooks"], cwd=checkout, check=True)


def new_project(name, destination, *, skip_banner=False):
    name = name.strip()
    if not name:
        raise ValueError("Enter a project name.")
    destination = destination.expanduser().absolute()
    if destination.exists() or destination.is_symlink():
        raise ValueError(f"Choose a new directory. Already exists: {destination}")

    revision = subprocess.check_output(
        ["git", "rev-parse", "--verify", "HEAD"], cwd=ROOT, text=True
    ).strip()
    boilerplate_version = _boilerplate_version_for(ROOT)
    committed_tree = subprocess.check_output(
        ["git", "archive", "--format=zip", revision], cwd=ROOT
    )
    with tempfile.TemporaryDirectory(dir=destination.parent) as directory:
        checkout = Path(directory) / "checkout"
        with zipfile.ZipFile(io.BytesIO(committed_tree)) as archive:
            archive.extractall(checkout)
        if check(checkout)["kind"] != "template":
            raise ValueError("Run new from a committed template checkout.")
        _initialize_project_tree(
            checkout, name, revision, boilerplate_version, skip_banner=skip_banner, init_git=True
        )

        if os.name == "nt":
            # On Windows rename fails if the destination already exists.
            checkout.rename(destination)
        else:
            destination.mkdir()
            try:
                checkout.replace(destination)
            except OSError:
                destination.rmdir()
                raise
    print(f"Created {destination} from v{boilerplate_version} ({revision})")


def init_project(name, *, skip_banner=False, force=False, root=ROOT):
    root = Path(root).resolve()
    name = name.strip()
    if not name:
        raise ValueError("Enter a project name.")
    state = check(root)
    if state["kind"] == "project" and not force:
        raise ValueError("Project is already initialized. Pass --force to re-initialize.")
    revision = "0" * 40
    if (root / ".git").exists():
        try:
            revision = subprocess.check_output(
                ["git", "rev-parse", "--verify", "HEAD"], cwd=root, text=True
            ).strip()
        except subprocess.SubprocessError:
            revision = "0" * 40
    boilerplate_version = _boilerplate_version_for(root)
    _initialize_project_tree(
        root, name, revision, boilerplate_version, skip_banner=skip_banner, init_git=False
    )
    print(f"Initialized {root} as '{name}' from boilerplate v{boilerplate_version} ({revision})")


def check_generation():
    if check(ROOT)["kind"] != "template":
        print("Generation check applies to the source template.")
        return
    with tempfile.TemporaryDirectory(prefix="stopwatch-generation-") as temp:
        checkout = Path(temp) / "Generated StopWatch"
        new_project("Generation smoke test", checkout)
        state = check(checkout)
        branch = subprocess.check_output(
            ["git", "branch", "--show-current"], cwd=checkout, text=True
        ).strip()
        revision = subprocess.check_output(
            ["git", "rev-parse", "--verify", "HEAD"], cwd=ROOT, text=True
        ).strip()
        bp = state.get("boilerplate") or {}
        if (
            branch != "main" or state["stage"] != "00"
            or state["template_revision"] != revision
            or bp.get("revision") != revision
            or bp.get("repo") != boilerplate_upgrade.DEFAULT_REPO
            or (checkout / ".pio").exists()
        ):
            raise ValueError("Generated project has unexpected Git, stage, lineage, or build state.")
        branding = json.loads((checkout / "tools" / "branding.json").read_text(encoding="utf-8"))
        if branding.get("version") != "0.1.0":
            raise ValueError("Generated project did not reset tools/branding.json version to 0.1.0.")
        report = (checkout / BUG_REPORT).read_text(encoding="utf-8")
        if report.partition(BUG_LOG_MARKER)[2] != EMPTY_BUG_LOG:
            raise ValueError("Generated project inherited entries in the bug log.")
        testing = (checkout / TESTING_REPORT).read_text(encoding="utf-8")
        if testing.partition(EVIDENCE_LOG_MARKER)[2] != EMPTY_EVIDENCE_LOG:
            raise ValueError("Generated project inherited template entries in the evidence log.")
        changelog = (checkout / "CHANGELOG.md").read_text(encoding="utf-8")
        if "Generation smoke test" not in changelog or revision not in changelog:
            raise ValueError("Generated project did not reset CHANGELOG.md cleanly.")
        if not (checkout / "LICENSE").is_file():
            raise ValueError("Generated project is missing default MIT LICENSE.")
        hooks_path = subprocess.check_output(
            ["git", "config", "--local", "--get", "core.hooksPath"], cwd=checkout, text=True
        ).strip()
        if hooks_path != ".githooks" or not os.access(checkout / ".githooks/pre-push", os.X_OK):
            raise ValueError("Generated project did not enable its main push guard.")
        print("Generated project passed layout, lineage, banner, bug/evidence log, license, and Git checks.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("status", help="Show the current stage and document.")
    commands.add_parser("check", help="Validate status and lifecycle files.")
    doctor = commands.add_parser("doctor", help="Inspect repository health and local toolchains.")
    doctor.add_argument("--json", action="store_true", help="Print doctor output as JSON.")
    commands.add_parser("check-generation", help="Check a fresh project from the committed template.")
    stage = commands.add_parser("set-stage", help="Record a stage and its current focus.")
    stage.add_argument("stage", choices=STAGES)
    stage.add_argument("focus")
    verification = commands.add_parser("verify", help="Run native and firmware checks.")
    verification.add_argument("--native-only", action="store_true")
    verification.add_argument(
        "--module", action="append", choices=MODULE_TARGETS, default=[],
        help="Add checks for an opt-in module. Repeat to check several.",
    )
    verification.add_argument(
        "--capture-dir", type=Path, default=None,
        help="Optional directory to save round LVGL replay PNG captures.",
    )
    new = commands.add_parser("new", help="Start a project from the committed template.")
    new.add_argument("name")
    new.add_argument("destination", type=Path)
    new.add_argument("--skip-banner", action="store_true", help="Skip re-rendering 04. Documentation/header-banner.png.")

    init = commands.add_parser("init", help="Initialize this repository in place after 'Use this template'.")
    init.add_argument("name")
    init.add_argument("--skip-banner", action="store_true", help="Skip re-rendering 04. Documentation/header-banner.png.")
    init.add_argument("--force", action="store_true", help="Re-initialize even if kind is already 'project'.")

    version_cmd = commands.add_parser("version", help="Compare recorded boilerplate version with latest release.")
    version_cmd.add_argument("--offline", action="store_true", help="Skip remote GitHub/git tag queries.")
    version_cmd.add_argument("--json", action="store_true", help="Output JSON.")
    version_cmd.add_argument("--remote-url", default=None, help=argparse.SUPPRESS)

    adopt = commands.add_parser("adopt", help="Record starting boilerplate lineage in an existing project.")
    adopt.add_argument("--version", required=True, help="Baseline boilerplate version (e.g. 1.1.0).")
    adopt.add_argument("--revision", default=None, help="Baseline boilerplate commit SHA.")
    adopt.add_argument("--repo", default=boilerplate_upgrade.DEFAULT_REPO)
    adopt.add_argument("--remote-url", default=None, help=argparse.SUPPRESS)

    upgrade = commands.add_parser("upgrade", help="Inspect or apply updates from the boilerplate repository.")
    upgrade_mode = upgrade.add_mutually_exclusive_group(required=True)
    upgrade_mode.add_argument("--check", action="store_true", help="Show changelog and upgrade notes between versions.")
    upgrade_mode.add_argument("--plan", action="store_true", help="Preview managed/merge/project-owned diffs.")
    upgrade_mode.add_argument("--apply", action="store_true", help="Apply upgrade patch on a new branch via 3-way merge.")
    upgrade.add_argument("--to", default=None, help="Target boilerplate tag or version (default: latest release).")
    upgrade.add_argument("--branch", default=None, help="Branch name to create for --apply.")
    upgrade.add_argument("--managed-only", action="store_true", help="Only apply 'managed' paths, skipping 'merge' paths.")
    upgrade.add_argument("--remote-url", default=None, help=argparse.SUPPRESS)

    sync_gh = commands.add_parser("sync-github", help="Sync description, topics, and homepage from tools/branding.json.")
    sync_gh.add_argument("--repo", default=None, help="Optional owner/repo target (defaults to current GitHub remote).")
    sync_gh.add_argument("--dry-run", action="store_true", help="Print the validated GitHub metadata plan without editing.")
    sync_gh.add_argument("--no-delete-branch", action="store_true", help="Do not pass --delete-branch-on-merge.")
    sync_gh.add_argument("--enable-discussions", action="store_true", help="Enable GitHub Discussions on the repository.")

    args = parser.parse_args()

    try:
        if args.command == "status":
            show_status(read_status(ROOT))
        elif args.command == "check":
            check(ROOT)
            print("Project files and status are valid.")
        elif args.command == "doctor":
            report = doctor_report(ROOT)
            if args.json:
                print(json.dumps(report, indent=2, ensure_ascii=False))
            else:
                print_doctor(report)
            if not report["layout_ok"] or report["security_audit_findings"] > 0:
                raise ValueError("Doctor found layout or security audit issues.")
        elif args.command == "check-generation":
            if uses_project_verification(read_status(ROOT)):
                print("check-generation applies to the boilerplate template only; skipped.")
            else:
                check_generation()
        elif args.command == "set-stage":
            if not args.focus.strip():
                raise ValueError("Describe the focus of the stage.")
            state = check(ROOT)
            state.update(stage=args.stage, focus=args.focus.strip())
            write_status(ROOT, state)
            show_status(state)
        elif args.command == "verify":
            state = read_status(ROOT)
            if uses_project_verification(state):
                verify_project(state, args.native_only)
            else:
                verify(args.native_only, set(args.module), args.capture_dir)
        elif args.command == "new":
            new_project(args.name, args.destination, skip_banner=args.skip_banner)
        elif args.command == "init":
            init_project(args.name, skip_banner=args.skip_banner, force=args.force)
        elif args.command == "version":
            info = boilerplate_upgrade.get_version_info(ROOT, offline=args.offline, remote_url=args.remote_url)
            if args.json:
                print(json.dumps(info, indent=2, ensure_ascii=False))
            else:
                print(f"Boilerplate: {info['boilerplate_repo']}")
                print(f"Recorded version: {info['current_version'] or 'untracked'} ({info['current_revision'] or 'no revision'})")
                print(f"Latest release: {info['latest_version'] or 'unavailable'} ({info['status']})")
        elif args.command == "adopt":
            lineage = boilerplate_upgrade.adopt_boilerplate(
                ROOT, args.version, revision=args.revision, repo=args.repo, remote_url=args.remote_url
            )
            print(json.dumps(lineage, indent=2, ensure_ascii=False))
        elif args.command == "upgrade":
            if args.check:
                res = boilerplate_upgrade.upgrade_check(ROOT, to_version=args.to, remote_url=args.remote_url)
                print(f"Upgrade notes from {res['from_version'] or 'unknown'} -> {res['to_version']}:")
                for entry in res["entries"]:
                    print(f"\n## [v{entry['version']}] - {entry['date']}")
                    print(entry["upgrade_notes"] or entry["body"])
            elif args.plan:
                res = boilerplate_upgrade.upgrade_plan(ROOT, to_version=args.to, remote_url=args.remote_url)
                print(f"Upgrade plan {res['from_ref']} -> {res['to_ref']}:")
                for category in ("managed", "merge", "project_owned", "unclassified"):
                    items = res["changes"][category]
                    print(f"  {category} ({len(items)}):")
                    for item in items:
                        print(f"    {item['status']}  {item['path']}")
            elif args.apply:
                res = boilerplate_upgrade.upgrade_apply(
                    ROOT,
                    to_version=args.to,
                    branch=args.branch,
                    remote_url=args.remote_url,
                    managed_only=args.managed_only,
                )
                print(json.dumps(res, indent=2, ensure_ascii=False))
                if res["conflicts"]:
                    raise ValueError("Upgrade applied with 3-way conflicts: " + ", ".join(res["conflicts"]))
        elif args.command == "sync-github":
            plan = sync_github_metadata(
                ROOT,
                repo=args.repo,
                dry_run=args.dry_run,
                enable_delete_branch=not args.no_delete_branch,
                enable_discussions=args.enable_discussions,
            )
            print(json.dumps(plan, indent=2, ensure_ascii=False))
    except (OSError, ValueError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Project command failed: {error}\n")


if __name__ == "__main__":
    main()
