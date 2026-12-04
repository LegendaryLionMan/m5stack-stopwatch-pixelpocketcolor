"""Show and verify the lifecycle of an existing StopWatch project."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
STAGES = {
    "00": "00. Requirements/REQUIREMENTS.md",
    "01": "01. Planning/PLAN.md",
    "02": "02. Implementation/MODULES.md",
    "03": "03. Testing/TESTING.md",
    "04": "04. Documentation/DEVELOPMENT.md",
    "05": "05. Go-Live/RELEASE.md",
}
DOCUMENTS = (
    *STAGES.values(),
    "01. Planning/IDEAS.md",
    "03. Testing/BUG_REPORT.md",
    "04. Documentation/SKILLS.md",
    "04. Documentation/M5STACK-ECOSYSTEM.md",
    ".agents/skills/stopwatch-project/SKILL.md",
    "AGENTS.md",
    "README.md",
)


def project_status():
    state = json.loads((ROOT / "project-status.json").read_text(encoding="utf-8"))
    if not isinstance(state, dict) or state.get("stage") not in STAGES:
        raise ValueError("project-status.json must name a stage from 00 to 05.")
    for key in ("name", "focus", "template_revision"):
        if not isinstance(state.get(key), str) or not state[key].strip():
            raise ValueError(f"project-status.json must give {key}.")
    return state


def checks_for(state):
    checks = state.get("verification")
    if not isinstance(checks, list):
        raise ValueError("project-status.json must list verification commands.")
    for check in checks:
        if not isinstance(check, dict) or check.get("scope") not in ("host", "build"):
            raise ValueError("Each verification entry needs a host or build scope.")
        name = check.get("name")
        argv = check.get("command")
        if not isinstance(name, str) or not name or not isinstance(argv, list) or not argv:
            raise ValueError("Each verification entry needs a name and command.")
        if not all(isinstance(arg, str) and arg for arg in argv):
            raise ValueError(f"Verification arguments for {name} must be non-empty strings.")
    return checks


def check_layout(state):
    documents = list(DOCUMENTS)
    if reference := state.get("quick_reference"):
        if not isinstance(reference, str) or not reference.endswith(".html"):
            raise ValueError("quick_reference must name a project HTML file.")
        documents.append(reference)
    missing = [path for path in documents if not (ROOT / path).is_file()]
    if missing:
        raise ValueError("Missing project files: " + ", ".join(missing))
    checks = checks_for(state)
    if not checks and state["stage"] not in ("00", "01"):
        raise ValueError("Add verification commands for an implemented project.")
    print("Project files and status are valid.")


def executable(name):
    if name == "bash" and os.name == "nt":
        # Prefer Git Bash to the Windows Subsystem for Linux launcher.
        git = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git/bin/bash.exe"
        if git.is_file():
            return str(git)
    candidates = ("pio", "platformio") if name == "pio" else (name,)
    for candidate in candidates:
        if path := shutil.which(candidate):
            return path
    raise FileNotFoundError(f"{name} is required for this check.")


def verify(state, native_only):
    check_layout(state)
    checks = [item for item in checks_for(state) if not native_only or item["scope"] == "host"]
    if not checks:
        print("No host/build commands are configured for this stage.")
        return

    failed = []
    for check in checks:
        name = check["name"]
        program, *args = check["command"]
        print(f"Running {name} ({program} {' '.join(args)})", flush=True)
        try:
            subprocess.run([executable(program), *args], cwd=ROOT, check=True)
        except (OSError, subprocess.CalledProcessError) as error:
            failed.append(name)
            print(f"{name} failed: {error}", file=sys.stderr, flush=True)
    if failed:
        raise ValueError("Failed verification checks: " + ", ".join(failed))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("status", help="Show the stage and next work.")
    commands.add_parser("check", help="Check the project documentation layout.")
    verify_command = commands.add_parser("verify", help="Run the project's verification commands.")
    verify_command.add_argument("--native-only", action="store_true", help="Run host checks only.")
    args = parser.parse_args()
    try:
        state = project_status()
        if args.action == "status":
            document = STAGES[state["stage"]]
            print(state["name"])
            print(f"Stage: {document.split('/')[0]}")
            print(f"Focus: {state['focus']}")
            print(f"Read: {document}")
        elif args.action == "check":
            check_layout(state)
        else:
            verify(state, args.native_only)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Project command failed: {error}\n")


if __name__ == "__main__":
    main()
