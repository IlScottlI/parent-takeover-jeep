---
title: "Feature 001 progress: Starter foundation"
summary: Where Feature 001 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-001]
order: 1
---

# Feature 001 progress: Starter foundation

**Status:** Published 2026-09-28 as a public template repository; the gate passes on GitHub. Not released: the starter has no release. Next: the new person runs the setup on their machine.
**Updated:** 2026-09-28 20:03 EDT, by Claude Code. **Branch:** `main`, first commit `33931f3`. **Spec:** [Feature 001](../features/001-starter-foundation.md).
**Time so far:** 27 min over 2026-09-28 (19:16 to 19:38, 19:58 to 20:03). The start and finish times of steps 1 to 6 are reconstructed; the steps overlapped.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria | Done | 19:25 | 19:27 | 2 min | E1 and E2 passed, [spec, Step 0](../features/001-starter-foundation.md#design-exit-criteria-step-0) |
| 1 | Record folders, templates and standing pages | Done | 19:27 | 19:33 | 6 min | Record check 0 errors, 0 warnings |
| 2 | Record check, tests, gate, CI workflow | Done | 19:27 | 19:35 | 8 min, alongside step 1 | `test_check_record.py` 35 passed, 0 failed; the CI workflow is written and has not run |
| 3 | Plugin declaration and the doctor script | Done | 19:31 | 19:34 | 3 min | S2.1 to S2.3 in `test_scripts.py`; doctor on the build machine reports the plugin installed |
| 4 | Instruction files, commands, subagents, settings | Done | 19:31 | 19:33 | 2 min | `AGENTS.md` 49 lines; S3.1 in `test_scripts.py`; S3.2 by the record check |
| 5 | Hooks | Done | 19:31 | 19:35 | 4 min | S6.1 and S6.2 in `test_scripts.py`, 30 commands fed to the guard |
| 6 | Naming script and README | Done | 19:33 | 19:35 | 2 min | S7.1 and S7.2 in `test_scripts.py` |
| 7 | Full gate, search for names, record finished | Done | 19:35 | 19:38 | 3 min | `bash tools/ci.sh` passed, 57 tests; search for names found none |
| 8 | Owner's answers recorded, license added | Done | 19:58 | 20:00 | 2 min | D2, D3, D6, D7 in the spec; S8.1 in `test_scripts.py`; `bash tools/ci.sh` passed, 58 tests |

## Waiting on a decision

- Nothing waiting.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| E1, settings formats against the shipped schema | Passed, with two items taken from the documentation only | 2026-09-28 19:27 |
| E2, plugin skills visible in a session | Passed, six listed | 2026-09-28 19:27 |
| Record check, first run on the tree | 0 errors, 0 warnings | 2026-09-28 19:33 |
| `test_check_record.py` and `test_scripts.py`, first run | 57 passed, 0 failed | 2026-09-28 19:35 |
| `bash tools/ci.sh` | Passed | 2026-09-28 19:35 |
| `bash tools/doctor.sh` on the build machine | 1 missing: project name, as expected of the unnamed starter; plugin ok | 2026-09-28 19:35 |
| `test_scripts.py` after the spec was edited | 20 passed, 2 failed: S2.2 and S7.1 ran the record check in a copy whose generated page was stale | 2026-09-28 19:36 |
| `test_scripts.py` after the tests refresh the page in their copy | 22 passed, 0 failed | 2026-09-28 19:36 |
| `bash tools/ci.sh`, final | Passed: record check 0 errors, 57 tests passed, 5 scripts parse | 2026-09-28 19:36 |
| Search of the tree for the names of employers, products, customers, hosts and people | No match. The account that hosts the skills repository appears in 3 files, by design | 2026-09-28 19:37 |
| `test_scripts.py` with the license test | 23 passed, 0 failed | 2026-09-28 19:59 |
| `bash tools/ci.sh` after the review | Passed: record check 0 errors, 58 tests passed, 5 scripts parse | 2026-09-28 20:00 |
| Search of the tree for names, repeated, and of the staged changes | No match | 2026-09-28 20:00 |
| Gate workflow on GitHub, first push | Passed in 11 s, run 36501010557 | 2026-09-28 20:01 |
| Anonymous clone of the public repository: gate, naming script, doctor | Gate passed, 58 tests; named once; doctor reported ready | 2026-09-28 20:02 |

## Log

- 2026-09-28 19:16 Started. Read the skills repository and the owner's brief.
- 2026-09-28 19:25 Spec drafted with open questions, each with a recommended answer. Step 0 started.
- 2026-09-28 19:27 Step 0 done. A summary of the documentation gave the wrong shape for hooks and marketplaces; the
  schema shipped with the tool was followed. Rule added to the architecture page.
- 2026-09-28 19:28 First design copied the skills into the repository.
- 2026-09-28 19:30 Owner decided the repository will be public and that the new person gets access to the skills
  repository (D1, D4). The copied skills and the sync script were removed; the skills load as a plugin. Spec
  revised: S2 rewritten, S3 reduced to two subagents, scenarios S2.1 to S2.3, S3.3 and S5.6 added.
- 2026-09-28 19:35 Steps 1 to 6 done. Gate passed.
- 2026-09-28 19:36 Recorded results in the spec with test counts written before counting: 33 and 24. The counts are
  35 and 22; corrected. The edit made the generated page stale and two script tests failed; tests fixed to refresh
  their own copy.
- 2026-09-28 19:38 Step 7 done. Stopping for the owner's review. Not tested: a session started from a fresh clone,
  the plugin installing on another machine, the CI workflow on GitHub.
- 2026-09-28 19:58 Owner answered Q1 to Q4: stack-neutral, keep Feature 001, MIT, `spec-driven-starter`. Recorded
  as D2, D3, D6, D7. Both assumed answers were confirmed, so nothing built had to change.
- 2026-09-28 20:00 `LICENSE` added with scope item S8 and its test. Gate passed, 58 tests. Waiting for the owner's
  yes to publish.
- 2026-09-28 20:01 Owner chose the no-reply address for commits (D8) and approved publishing as a public
  repository. Committed `33931f3`, created the repository, pushed `main`, marked it as a template. The three
  entries before this one were first written with times a few minutes ahead of the clock; corrected here.
- 2026-09-28 20:03 Gate passed on GitHub and from an anonymous clone. Still not tested: commands, subagents and
  hooks in a live session from a fresh clone, and the plugin installing on another machine.
