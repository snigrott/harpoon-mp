# Harpoon MP — Development Workflow and Branch Policy

> **Closed on December 30, 2026. All work now goes into `version-2.7`:** `git fetch origin && git switch version-2.7`. Do not start branches from here or open pull requests into `version-2.6`; what the rest of this page says about 2.6 is history.

> **ACTIVE DEVELOPMENT BASELINE: `version-2.6` ONLY.**

This policy applies to every contributor, automated agent, code change, test, rule update, issue implementation, generated-data commit, and project document.

## Mandatory branch selection

- All new development work MUST start from `version-2.6`.
- All code, test, schema, scenario, rules, roadmap, punch-list, documentation, and automated generated-data commits MUST target `version-2.6`.
- Before inspecting or editing files, verify the selected branch and current HEAD:
  ```sh
  git fetch origin
  git switch version-2.6
  git pull --ff-only origin version-2.6
  git switch -c <task>   # One branch for each fix; it returns by pull request.
  git status --short --branch
  ```
- The root launchers (`build_and_run.sh`, and `build_and_run.cmd` on Windows) enforce this branch, fetch and fast-forward-pull it, and refuse detached HEAD, local modifications, divergent history, or any other branch.
- When using GitHub APIs or other remote tools, every file read must explicitly specify `ref=version-2.6` and every write must explicitly specify the task's branch. Never rely on the repository default branch until it has been switched and verified.
- Pull requests for active development must target `version-2.6`. Do not commit directly to historical branches.

## Historical versions

- `archive/version-2.3` and `archive/version-2.4` are retained historical snapshots.
- `version-2.3`, `version-2.4` and `version-2.5` are retired development lines. Do not commit to them, cherry-pick from them, or use them as active specifications unless the project owner explicitly requests historical investigation.
- Plans and reports of versions 2.2 to 2.4 were removed from the 2.6 line; they are in the Git history and on the older branches. Verify current 2.6 code, tests, rules, and roadmap before treating any older document as authoritative.
- The 2.6 development line was created on December 27, 2026 from `version-2.5` at `f2dfc17`. The R2.5 release was built from `460cb38`.
- The 2.5 development baseline was created from the final 2.4 handoff commit. The archive branch preserves that baseline unchanged.

## Required completion discipline

- Keep implementation, tests, and documentation synchronized in the same work package.
- Update the relevant roadmap/punch-list status when work starts, changes scope, passes tests, or is deferred.
- Record the exact commit, tests run, and known limitations when reporting completion.
- Do not claim a change is implemented until it is merged into `version-2.6` and its relevant tests have passed.
- New version work must preserve generalized, data-driven mechanics; avoid platform-, ship-, weapon-, or scenario-specific code exceptions.

## Branch verification before every write

Confirm that the branch was started from `version-2.6` and belongs to this task. Changes reach `version-2.6` by pull request, once GitHub Actions passes; see [AGENTS.md](../AGENTS.md).

## Version number

The release number is stated once, in `project()` in `CMakeLists.txt`. Each build adds the current Git commit, with a `+` when it contains uncommitted changes.

The server sends both to each client that connects. The title bar shows one number while server and client agree, and both when they differ; **Help > About Harpoon-MP** always lists number and build for each. Whether they can play together is decided only by `NETWORK_PROTOCOL_VERSION`.
