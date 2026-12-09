# Boilerplate Lineage & Upgrade Specification

This specification defines a cross-boilerplate contract for tracking which boilerplate version a project was created from, checking upstream changes, and safely applying updates without overwriting project-specific code or documentation. Both **M5Stack StopWatch Boilerplate** (`legendarylionman-m5stack-stopwatch-boilerplate`) and **WebApp Boilerplate** (`legendarylionman-webapp-boilerplate`) share this contract.

---

## 1. Lineage Block in `project-status.json`

Every project initialized from a boilerplate (`kind == "project"`) records a `boilerplate` object in `project-status.json`:

```json
{
  "name": "My App",
  "kind": "project",
  "stage": "00",
  "focus": "Define the smallest user flow and its acceptance criteria.",
  "template_revision": "0123456789abcdef0123456789abcdef01234567",
  "boilerplate": {
    "repo": "LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate",
    "version": "1.1.0",
    "revision": "0123456789abcdef0123456789abcdef01234567",
    "synced_at": "2026-12-09"
  }
}
```

| Field | Meaning |
| :--- | :--- |
| `repo` | Canonical `<owner>/<name>` GitHub repository of the upstream boilerplate |
| `version` | Normalized SemVer (`MAJOR.MINOR.PATCH`) of the boilerplate release currently synced |
| `revision` | Full 40-char (SHA-1) or 64-char (SHA-256) Git commit SHA of that boilerplate release |
| `synced_at` | ISO-8601 date (`YYYY-MM-DD`) when the project was initialized, adopted, or last upgraded |

`template_revision` is retained alongside `boilerplate` for backward compatibility with older tooling.

---

## 2. Manifest Format (`tools/boilerplate-manifest.json`)

Each boilerplate ships a `tools/boilerplate-manifest.json` classifying repository paths into three tiers:

```json
{
  "schema_version": 1,
  "boilerplate_repo": "LegendaryLionMan/<boilerplate-name>",
  "managed": ["tools/project.py", "03. Testing/host/**", ".github/workflows/**"],
  "merge": ["README.md", "AGENTS.md", "platformio.ini"],
  "project_owned": ["project-status.json", "CHANGELOG.md", "00. Requirements/**", "02. Implementation/firmware/**"]
}
```

### Classification Rules & Precedence

1. **`project_owned` is evaluated first** and **never** modified by `upgrade --apply`.
2. **`managed`** covers boilerplate automation, governance policies, skills, CI workflows, and host hygiene tests. Applied cleanly via 3-way patch (`git apply --3way`).
3. **`merge`** covers shared entry files (`README.md`, `AGENTS.md`, `platformio.ini`, owner card, companion UI, shared docs) that derived projects commonly customize. Applied via `git apply --3way` so project edits are preserved or surfaced cleanly as conflict markers for review. Pass `--managed-only` to skip `merge` files during an upgrade.
4. **`unclassified`** paths (any path not matching a rule) default to **skipped** so unexpected files are never overwritten silently.

Pattern matching uses POSIX `/` paths: exact paths, `prefix/**` (matches `prefix` and everything beneath `prefix/`), and glob patterns.

---

## 3. Changelog Convention (`### Upgrade notes for derived projects`)

Every SemVer release section (`## [vX.Y.Z] - YYYY-MM-DD`) in the boilerplate's `CHANGELOG.md` MUST include an explicit subsection:

```markdown
### Upgrade notes for derived projects
- Summary of new tools/commands, breaking changes, or manual follow-up steps.
- Exact commands to run after applying the patch (e.g. `python tools/project.py check`).
```

When an owner or AI agent asks *"what is your boilerplate version vs latest, and what changed?"*, tools and agents parse these sections between the project's `boilerplate.version` and the target release.

---

## 4. Standard CLI Contract

Every compliant boilerplate exposes these commands (here via `python tools/project.py`):

| Command | Behavior |
| :--- | :--- |
| `init <name> [--skip-banner] [--force]` | Initialize an in-place checkout created via GitHub **"Use this template"**; writes `boilerplate` lineage, resets logs/changelog/branding, renders `header-banner.png`, activates `.githooks`. |
| `new <name> <dest> [--skip-banner]` | Create a new standalone checkout from committed `HEAD` with the same initialization. |
| `version [--offline] [--json]` | Compare `boilerplate.version` in `project-status.json` against the latest upstream GitHub release (`gh release view` with `git ls-remote --tags` fallback; `--offline` skips network queries). |
| `adopt --version <X.Y.Z> [--revision <sha>] [--repo <owner/repo>]` | Record starting `boilerplate` lineage in an existing repository that predates the boilerplate or `init`/`new`. |
| `upgrade --check [--to vX.Y.Z]` | Print `CHANGELOG.md` entries and `Upgrade notes for derived projects` between recorded and target versions. |
| `upgrade --plan [--to vX.Y.Z]` | Fetch upstream tags and list diff paths grouped by `managed`, `merge`, `project_owned (skipped)`, and `unclassified (skipped)`. |
| `upgrade --apply [--to vX.Y.Z] [--branch <name>] [--managed-only]` | Require a clean working tree, branch from current HEAD, apply a restricted binary patch (`managed` + optional `merge`) via `git apply --3way`, update `project-status.json` on clean apply, and print verification + PR steps. |

---

## 5. Project Registry Policy (`04. Documentation/PROJECTS.md`)

- Public boilerplates maintain a registry in `04. Documentation/PROJECTS.md` (and a showcase section in `README.md`) listing **public** repositories built with or adopted into the boilerplate.
- **Privacy rule**: Private repositories are **never** listed unless the repository owner explicitly opts in.
- Pre-boilerplate repositories (`kind` previously unversioned) are listed with status **`adopted`** once they adopt the contract or serve as a reference implementation.
