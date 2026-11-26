---
title: Process
summary: How a feature goes from idea to release in this repository, the four gates, the delivery loop, when to stop, and what the record check enforces.
category: General
audience: Developers
tags: [process, spec-driven, gates, delivery-loop]
order: 1
---

# Process

This page owns the project's working rules. The formats of the spec, the progress log and the docs are owned by the
skills of the `spec-driven-development` plugin; this page says when each is used and what the gate enforces. It is written for the
person and for the coding agent alike.

## The four gates

A feature passes four gates in order. Each is recorded in the spec's `**Status:**` line.

| # | Gate | Passes when | Command |
| --- | --- | --- | --- |
| 1 | Spec accepted | The owner has answered the open questions and accepted the spec; no clarification marker remains | `/spec <idea>` |
| 2 | Step 0 done | Every design exit criterion has a recorded result | `/build NNN` |
| 3 | Build verified | Every acceptance scenario has a result in the verification plan, and `bash tools/ci.sh` passes | `/build NNN` |
| 4 | Merged and released | One pull request carried the finished record and the owner merged it | `/finish NNN` |

No code is written for a feature before gate 1. No implementation step starts before gate 2.

## Sizing the work

| The change | Record |
| --- | --- |
| New capability, new data, new permission, new screen, or a change something else depends on | Full spec, from [the template](features/_template.md) |
| A fix or small change in one layer, with no schema or permission change | Small change record, from [the small template](features/_small-change-template.md) |
| Wording, styling with no behavior change, a dependency bump | The commit message, and the changelog when a user would notice |

## Delivery loop

Work in small vertical slices. Each step of a spec's implementation sequence is one slice. For every slice:

1. Name the outcome, the acceptance scenarios it proves and where the evidence goes.
2. Fix only the interfaces that slice needs.
3. Build the thinnest path that makes the outcome observable.
4. Run the narrowest test that proves it.
5. Run `bash tools/ci.sh`.
6. Update the progress log, the spec's verification plan and any doc whose facts changed.
7. Show the owner the behavior, then choose the next slice.

Do not finish every interface, every layer or every document before one behavior works end to end.

## Definition of ready

A slice is ready when all of these are named:

- the outcome, in the person's words;
- the acceptance scenarios it proves, by number;
- every external contract it depends on, with the source that defines the contract;
- the command that tests it;
- where the evidence is recorded.

A slice that depends on a contract nobody has confirmed is a discovery item. It produces a written report of what the
contract is. It does not produce code that guesses.

## Definition of done

A slice is done when the implementation, its test, the affected docs and the progress log were updated together, the
result is observable through the declared interface, failure paths behave as the spec says, and the gate passes.
"The code exists" is not done.

## Hard stop conditions

Stop and report to the owner, without inventing behavior, when:

- an external interface, message, schema or service differs from what the spec assumed, or cannot be confirmed;
- a design exit criterion fails;
- the work needs a secret, a credential or access that was not provided;
- the work needs a license, a legal or a pricing decision;
- the next step would delete data, rewrite history or change something outside the repository;
- the spec and the code disagree and the spec does not say which is right.

Record the stop in the progress log under **Waiting on a decision**, with a recommended answer.

## Evidence

Evidence is something another person can check: a commit hash, a test suite with its pass and fail counts, a
section of a spec, a link. "Tested locally" is not evidence. Large artifacts (recordings, datasets, screenshots sets)
stay outside the repository; commit a small manifest that names the revision, the exact command, the result and
where the artifact is kept.

A failed run is recorded as failed, next to the run that later passed.

## Verified and target state

[Status](status.md) lists what is verified to work now, with evidence. Specs describe the target. A page never
describes a target as if it were built. When a feature is verified, its row in the status page changes in the same
pull request.

## What the record check enforces

`python3 tools/check_record.py` reads the repository and exits non-zero on any error.

| Rule | Level |
| --- | --- |
| Every page under `docs/` whose name does not start with `_` has `title`, `summary`, `category`, `audience` and `tags` in its frontmatter | Error |
| Every relative link in `docs/`, `.claude/`, `AGENTS.md`, `CLAUDE.md`, `README.md` and `CHANGELOG.md` resolves to a file, and its anchor to a heading | Error |
| Each spec has one progress log with the same file name, each log has one spec, and no number is used twice | Error |
| A full spec has a Status line, a Requirements line, a Scope table, a Not in scope list, acceptance scenarios and a verification plan; each scope item has a scenario; each scenario has a verification row | Error |
| A small change record has a Status line, acceptance scenarios and a verification table | Error |
| A spec whose status is past Draft contains no clarification marker | Error |
| Every step state in a progress log is `Done`, `In progress`, `Not started` or `Blocked` | Error |
| Every requirement a spec cites exists, and every requirement is cited or marked deferred | Error |
| [Traceability](traceability.md) matches what `--write` generates | Error |
| No text matches the prefix of a known credential format | Error |
| Every subagent has `name` and `description`; the review agents have no editing tool | Error |
| `AGENTS.md` is at most sixty lines | Warning |

## Working efficiently

These rules save time and context in every session.

1. Run the narrowest test first, then the gate. Do not run the full gate to learn what one test would say.
2. Run a noisy command once, send its output to a file, and search the file. Do not rerun a command to see a
   different part of its output.
3. Take one snapshot of the working tree per cycle: `git status --short; git diff --stat`. Repeat it after an edit
   or a test, not between every inspection.
4. Read a file that will be used repeatedly once, in full.
5. Build a container image once and reuse it for every check until its inputs change.
6. Read repository files with the file tools. Fetch from the web only what is outside the repository.
