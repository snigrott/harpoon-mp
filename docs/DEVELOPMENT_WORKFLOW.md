# Harpoon MP — Development Workflow and Branch Policy

> **AUTHORITATIVE BASELINE: `version-2.4` ONLY.**

This policy applies to every contributor, automated agent, code change, test, rule update, issue implementation, and project document.

## Mandatory branch selection

- All development work MUST start from `version-2.4`.
- All code, test, schema, scenario, rules, roadmap, punch-list, and documentation commits MUST target `version-2.4`.
- Before inspecting or editing files, verify the selected branch and current HEAD:
  ```sh
  git fetch origin
  git switch version-2.4
  git pull --ff-only origin version-2.4
  test "$(git branch --show-current)" = "version-2.4"
  git status --short --branch
  ```
- If a local checkout is on any other branch, stop and switch to `version-2.4` before doing work. Never silently continue on the current branch.
- When using GitHub APIs or other remote tools, every file read must explicitly specify `ref=version-2.4` and every write must explicitly specify `branch=version-2.4`. Never rely on the repository default branch.

## Historical branches and documents

- `version-2.3` and its archive are historical snapshots only. Do not commit to them, cherry-pick from them, compare against them for current implementation, or use them as the active specification unless the project owner explicitly requests historical investigation.
- Version 2.2 and 2.3 documents are retained for provenance and historical context. They are not active work plans or implementation authority.
- Do not infer current behavior from an old document. Verify the current 2.4 code, tests, rules, and roadmap.
- The current authoritative planning sources are:
  1. [Implementation Roadmap 2.4](IMPLEMENTATION_ROADMAP_2.4.md)
  2. [Harpoon V Combat Model Punch List](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md)
  3. [Game Logic and Rules Reference](../rules/README.md)
  4. [Codebase Audit 2.4](CODEBASE_AUDIT_2.4.md), as a dated audit rather than a substitute for current code review.

## Required completion discipline

- Keep implementation, tests, and documentation synchronized in the same work package.
- Update the relevant roadmap/punch-list status when work starts, changes scope, passes tests, or is deferred.
- Record the exact commit, tests run, and any known limitations when reporting completion.
- Do not claim a change is implemented until it is committed to `version-2.4` and its relevant tests have passed.
- Do not change the active baseline without explicit project-owner direction.

## Branch verification before every write

Confirm the destination is `version-2.4` before creating or updating any file. A commit to another branch is out of scope and must not be made.
