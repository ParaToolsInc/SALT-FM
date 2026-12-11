# Agent Instructions for SALT-FM

Keep the diff as small, DRY and YAGNI as possible.
Re-read relevant files after each prompt and preserve user edits and comments.
Before finishing, check your work and point out anything the user may not have considered.
Use American English spelling in code, comments, docs and commit messages.
Update `README.md` when the behavior it describes changes, and note user-visible changes under `## [Unreleased]` in `CHANGELOG.md`, in the form that `.claude/skills/changelog-update/SKILL.md` gives.
Write code test-first, red-green-refactor: add a failing test and see it fail, write the least code to pass it, then refactor with the suite green; only push green commits.
Tests are ctest cases defined in `CMakeLists.txt`, with sources and fixtures under `tests/`. The tests of the git hooks are in `.githooks/tests/` (`ctest -L githooks`).
Mirror CI locally: run the jobs in `.github/workflows/` with the same commands and flags. The Linux matrix (`CI.yaml`, LLVM 19-23 with TAU in `salt-dev` containers) needs Docker; without it, say it was not reproduced.

## Git

- Inspect `git diff` and keep it focused.
- Never bypass git hooks: no `--no-verify`, `git commit -n`, or `core.hooksPath` override.
- Never set a `SALT_HOOK_ALLOW_*` variable, the escape hatch of a hook in `.githooks/`, unless the user tells you to.
- Never commit to `main`. Branch from `origin/main` with a short, relevant name.
- Fold related fixes into the commit they fix and update its message rather than adding a follow-up commit, until the branch is pushed; after that, fix in a new commit and never rewrite pushed commits.
- Pass multiline messages through `git commit -F` rather than literal `\n`.
- Open pull requests but never merge them; the user reviews and merges.

## Commit Message Format

- Make each commit one logical change.
- Subject: Conventional Commits, `type(scope): summary`, with a lowercase type and a scope of lowercase letters, digits, `-`, and `_`, e.g. `fix(cmake): anchor compiler-classifier regex`. The type is one of `build`, `chore`, `ci`, `docs`, `feat`, `fix`, `perf`, `refactor`, `revert`, `style`, and `test`. Use the imperative, and name the effect a user sees, not only the mechanism. Aim for 50 characters, prefix included, and never pass 72.
- Body, when the subject does not say it all: a `Problem:` label and a `Fix:` label, each with a dash list below it.
  - `Problem:` says what goes wrong and for whom, and the cause when the diff does not show it. Quote the exact error or the wrong output. For a feature, say what users could not do.
  - `Fix:` says what the change does, in plain words.
  - A rare `Note:` answers the one question a reviewer would ask, such as "why not X?".
  - For a change that fixes no problem (such as `docs`, `test`, or `ci`), write a plain dash list in place of the labels.
- Body budget: at most 4 bullets in all, of 1 or 2 sentences each, and at most 15 lines of at most 72 characters. A body that does not fit means the commit does too much: split it.
- Leave out lists of files, tests, and hunks, review history, and test results. What a reviewer needs beyond the budget goes in the PR body.
- Wrap filenames, code, and identifiers in backticks.
- End the body with `Closes #123` when the commit resolves the issue, or `Part of #123` for a step of a plan issue.

Example:

```
fix(cxx): don't add timers to constexpr functions

Problem:
- Timer code in a `constexpr` or `consteval` function can make the
  output fail to compile, because timer calls cannot run at compile
  time.

Fix:
- Skip these functions. Warn only when an include list entry names
  the function exactly, because the user asked for its timer.

Closes #147
```

## Pull Requests and Issues

- PR title: a Conventional Commits subject, as for a commit.
- Fill in `.github/PULL_REQUEST_TEMPLATE.md` for a PR, and `.github/ISSUE_TEMPLATE/bug.md` or `feature.md` for an issue. Keep the headings and follow the comments.
- Use `Closes #123` in the PR body for each issue the merge resolves, and `Part of #123` for a step of a plan issue.

## Terms

Use these terms in comments, messages that `saltfm` prints, commits, PRs, issues, and docs. Define a term where a user-facing text first uses it.

- Instrument: add timer code to a function or procedure.
- Timer code, setup code: the code that SALT-FM adds, as the README names it. "Insert" is a verb only: SALT-FM inserts timer code. The inserted code is never "an insert", except in a configuration key such as `function_begin_insert`.
- Instrumentation point: a position in the source where SALT-FM inserts code.
- Directive: every preprocessor line, such as a `#line` directive or an `#include` directive. Never "`#line` line". The GNU form `# 12 "file"` is a line marker.
- Physical line: the position of a line in its file.
- Computed line: the line number, and maybe the file, that the `#line` directives above a line give it, as compiler messages report it.
- Parent, or containing procedure: the procedure that contains a Fortran internal procedure. Never "host".
- Name option levels one by one: "at the `never` and `function` levels", not "below the `always` level".
- Write Fortran code in lowercase and in backticks: `module foo`.
- `-fsyntax-only` checks code; it does not compile it.

## CI Failures

- Fetch the complete log with `gh`.
- Reproduce failures locally before fixing when possible: Linux failures in the `salt-dev` Docker containers CI uses.
- Some failures can't be reproduced locally: race conditions, network glitches, or an OS, hardware, or compiler you don't have (e.g. Apple silicon). Re-run the job once first; if it passes, report it as flaky. Otherwise say so, explain the likely cause from the log, and fix from the log.

## AI Attribution

- Never add `Co-Authored-By` or other AI attribution trailers to commits or pull requests and never GPG-sign agent commits.
- Do not identify an AI tool as an author, co-author, committer or signatory of a commit, including through an `Assisted-by`, `Co-developed-by` or similar commit trailer.

## Shell

- Use `&>/dev/null` instead of `>/dev/null 2>&1`.
- Put a comment immediately above each `shellcheck disable` explaining why it is needed.

## Environment Variables

- On/off variables use `getEnvBool` (`include/env_bool.hpp`) in C++ and `env_bool` (`src/salt-common.sh`) in bash: off when unset, empty, `0`, `false`, `no`, or `off`, in any case; on otherwise.
- Multi-way choices validate the value against a list of allowed values, as `canonical_value` in `src/saltfm.in` does.
