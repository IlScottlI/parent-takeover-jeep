---
title: "TP-NNN: <Name>"
summary: <One sentence: what this procedure tests, at which level, for which feature.>
category: Test Procedures
audience: Developers
tags: [testing, procedure, feature-NNN]
order: NNN
---

# TP-NNN: <Name>

**Status:** Draft, <YYYY-MM-DD>. <Reviewed by the owner, YYYY-MM-DD, for firmware revision <commit>.>
**Feature:** [Feature NNN](../features/NNN-<name>.md), step <n>. **Level:** <Bench, no actuator / Bench, actuator on a fixture / Wheels-up / Ground>.
**Firmware revision:** `<commit>`, built with `<exact command>`.

## Purpose

<What this run proves, by acceptance scenario number.>

## Setup

| Item | State |
| --- | --- |
| Rider | None. Seat empty or ballast only |
| Drive wheels | <Off the ground on a stand / not applicable on the bench> |
| Drive motors | <Unplugged / connected> |
| Servo | <Absent / on the fixture, horn free / on the vehicle linkage> |
| Servo supply | <Off / bench supply limited to N A / vehicle servo supply> |
| Main switch | Within reach of a person who does nothing else |
| Instruments | <Console, logic analyzer, multimeter, spring scale> |

## Preconditions

- [ ] The feature's spec is accepted and this TP's status is Reviewed for the revision above.
- [ ] Hands are out of the linkage and away from the servo horn.
- [ ] <Each other condition that must hold before step 1>

## Steps

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | <action> | <what must be seen> | |

## Abort

Stop at once, switch off the main switch (or the servo supply on the bench), and record what happened, if:

- anything moves that the current step did not command;
- any reading or behavior differs from the expected result in a way that is not obviously the instrument's fault;
- <each condition specific to this procedure>.

## Evidence

<Where the results, captures and recordings of the run are recorded.>
