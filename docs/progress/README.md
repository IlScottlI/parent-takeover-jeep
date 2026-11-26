---
title: Progress logs
summary: The format of a feature's progress log, when it is updated, and the four step states the record check accepts.
category: Progress
audience: Developers
tags: [progress, log, format]
order: 0
---

# Progress logs

A progress log says how far the work on one feature has got, so that anyone can answer "where are we?" without
reading a conversation or the git history. The log has the same file name as its spec. Start one from
[the template](_template.md).

## When the log is updated

The log is updated before moving on, each time:

- a step starts or finishes;
- a test suite or check completes, with its counts, pass or fail;
- a commit is made, with its hash;
- a decision is needed from the owner, or arrives;
- work stops for any reason.

## Format

| Part | Holds |
| --- | --- |
| `**Status:**` | One line that tells the next reader what to do |
| `**Updated:**`, `**Branch:**`, `**Spec:**` | When and by whom, the branch, a link to the spec |
| `**Time so far:**` | Total working time and the span it covers |
| `## Steps` | One row per step of the spec's implementation sequence |
| `## Waiting on a decision` | Each open question, who decides, the recommended answer; or "Nothing waiting." |
| `## Verification` | Each suite or check that ran, its result, when |
| `## Log` | Append-only, newest last, one or two lines per entry |

## Step states

A step's state is exactly one of `Done`, `In progress`, `Not started`, `Blocked`. The record check rejects any other
value.

## Rules

1. Times are wall-clock, with the zone named once. A time filled in afterwards is marked reconstructed.
2. Evidence can be checked by someone else: a commit hash, a suite with its counts, a section of the spec.
3. A failing run is logged as failing. A skipped step says it was skipped and why.
4. The log is never deleted. When the feature is released, the status says so and the log stays.
5. No secrets.

The progress-log skill carries the full guidance and a worked example.
