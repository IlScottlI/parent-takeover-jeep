---
title: "Feature 004 progress: instrument cluster UI"
summary: Where Feature 004 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-004]
order: 4
---

# Feature 004 progress: instrument cluster UI

**Status:** Spec revised after the owner's review (D5 to D19); waiting for the owner's acceptance. No UI code until
the spec is accepted and Step 0 is recorded.
**Updated:** 2026-11-17 18:53 EST, by the agent. **Branch:** `feature/002-system-specification` while the specs are drafted together; `feature/004-instrument-cluster-ui` for the build. **Spec:** [Feature 004](../features/004-instrument-cluster-ui.md).
**Time so far:** none on the build.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria E1 to E5 | Not started | | | | |
| 1 | Skeleton, containers, theme and shell; tests in the gate | Not started | | | | |
| 2 | View model, link interface, simulator and scenarios | Not started | | | | |
| 3 | Drive and Diagnostics | Not started | | | | |
| 4 | Service | Not started | | | | |
| 5 | Settings | Not started | | | | |
| 6 | Golden screenshots, tailnet preview, owner review | Not started | | | | |

## Waiting on a decision

- The owner's acceptance of the revised spec. Q1 to Q9 were answered on 2026-11-17 (D5 to D13).
- Feature 002 Q11 (two-way cluster link) and Q12 (service interlock), which this feature depends on.
- E1 needs `sudo apt install python3.14-venv` on the workstation before esptool can read the panel.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |

## Log

- 2026-11-17 18:14 EST Owner approved the feature in principle with its four sections. Spec drafted. Workstation facts for Step 0:
  Docker, gcc and make present; CMake, SDL2 and Emscripten absent, so builds are planned in pinned containers;
  `tailscale serve` already serves another app on its own port, which the preview must leave alone. The panel was
  seen on USB as a CH340 serial bridge; nothing has been read from or written to it.
- 2026-11-17 18:53 EST Owner's review applied: Q1 to Q9 recorded as D5 to D13; corrections recorded as D14 to D19 (provisional
  calibration and restricted direction verification before the final commit; separate servo setup, power-removed
  linkage reconnection and linkage calibration; "Communication lost — vehicle state unknown"; E4 on a skeleton with
  measurements repeated after implementation; module health scenarios; TP-003 kept separate). All 15 findings of the
  second independent review resolved in the spec and the system pages. Added scope S11 (Network and Module Health),
  scenarios SC12 to SC20, acceptance scenarios S3.3 to S3.7, S5.5 to S5.13 and S11.1 to S11.4, and the authority label
  table.

