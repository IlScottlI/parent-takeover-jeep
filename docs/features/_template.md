---
title: "Feature NNN: <Name>"
summary: <One sentence: what this feature delivers, and its status once it has one.>
category: Feature Specs
audience: Developers
tags: [<area>, <another-area>]
order: NNN
---

# Feature NNN: <Name>

**Status:** Draft, <YYYY-MM-DD>. <Updated as it moves: reviewed and accepted, Step 0 done, in implementation on `feature/NNN-<name>`, released in vX.Y.Z.>
**Progress:** [log](../progress/NNN-<name>.md).
**Requirements:** <R1, R2 from docs/requirements.md, or None.>

**In one sentence:** <what the person can do when this is done.>

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | <one checkable item> | P1 |
| S2 | <another> | P2 |

**Not in scope:**

- <each thing someone might expect and will not get, and where it lives if elsewhere>

## Acceptance scenarios

- **S1.1** Given <state>, when <the person does>, then <what they see or what is stored>.
- **S1.2** Given <state>, when <the failure path>, then <what they see>.
- **S2.1** Given <state>, when <action>, then <result>.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| <what the system does today> | Modified: <how> / Removed | [guide](../guides/<page>.md#<section>) |

None, if the feature only adds.

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | <what was chosen, and why in a clause> | [section](#design) |

## Why

<The problem, who has it, what they do today, and what changes. Two or three paragraphs at most.>

## What the person sees

1. <Step by step, from where they start to what they end with. Name screens, commands and messages exactly.>

## Design

<One subsection per layer the project has. Name concrete artifacts: a file, a function, a route, a table.>

### Data

### Backend

### Interface

### Permissions

### Migration and rollback

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | <the question> | <what the build will assume> | <owner> |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | <small experiment that removes a risky unknown> | <measurable condition> | Pending |

No implementation begins until every criterion has a recorded result.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | <suite, run, or manual steps> | <file or page> | Pending |
| S1.2 | | | Pending |
| S2.1 | | | Pending |

**Not tested:** <what is deliberately left out, and why.>

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | Design exit criteria run and recorded | |
| 1 | <first shippable slice> | 0 |

## Implementation record

<Empty until the build. Then: what differed from the plan and why, with links to commits and the progress log.>
