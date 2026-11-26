---
title: "Feature 001: Starter foundation"
summary: The foundation every project made from this starter begins with, an agent setup for Claude Code, the spec-driven skills as a plugin, the record folders and a gate that checks the record. Reviewed, built, verified and published on 2026-09-28.
category: Feature Specs
audience: Developers
tags: [foundation, agent-setup, plugin, record-check]
order: 1
---

# Feature 001: Starter foundation

**Status:** Reviewed 2026-09-28: the owner answered Q1 to Q4 (D2, D3, D6, D7). Drafted, built and verified the same day, ahead of the review. Step 0 done 2026-09-28. Published 2026-09-28 as a public template repository, first commit `33931f3`. Not released: the starter has no release.
**Progress:** [log](../progress/001-starter-foundation.md).
**Requirements:** R1, R2, R3, R4, R5.

**In one sentence:** A person new to Claude Code can copy this repository, name their project, and have an agent that
writes a spec before code, logs progress while building, and cannot pass the gate with an incomplete record.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | One canonical agent instruction file, `AGENTS.md`, under sixty lines, with `CLAUDE.md` importing it | P1 |
| S2 | The spec-driven skills declared as a plugin in `.claude/settings.json`, and a script, `tools/doctor.sh`, that says whether the machine is ready | P1 |
| S3 | Four commands (`/spec`, `/build`, `/status`, `/finish`) and two subagents (`spec-reviewer`, `verifier`) | P1 |
| S4 | The record folders with their templates (`docs/features/`, `docs/progress/`) and the standing pages (process, architecture, requirements, status) | P1 |
| S5 | A record check, `tools/check_record.py`, that fails on an incomplete record, run by one gate, `tools/ci.sh`, locally and in CI | P1 |
| S6 | A session-start hook that tells the agent where the work stands, and a guard hook that blocks git commands that rewrite history | P2 |
| S7 | A naming script, `tools/new-project.sh`, and a `README.md` that takes the new person from copy to first accepted spec | P1 |
| S8 | The MIT license, in `LICENSE` | P1 |

**Not in scope:**

- An application stack. The starter ships no web framework, no database and no build system. The first feature of
  the derived project chooses the stack and adds its build and test commands to the gate.
- A copy of the skills. The skills stay in their own repository and are loaded as a plugin (D1).
- A generated documentation site. The docs are read as Markdown, in the repository.
- Installing Claude Code, signing in, or choosing a model. The `README.md` links to the official instructions.
- Creating the public repository on GitHub and pushing to it. The owner does that, or approves it, after this
  feature (D7).
- Support for other assistants beyond reading `AGENTS.md`. The hooks, commands and subagents are for Claude Code.
- Release packaging. The starter has a changelog and no release assets.

## Acceptance scenarios

- **S1.1** Given a fresh copy, when the record check runs, then every link in `AGENTS.md` resolves and the file that
  `CLAUDE.md` imports exists.
- **S1.2** Given `AGENTS.md` grows past sixty lines, when the record check runs, then it reports a warning naming the
  file and the line count.
- **S2.1** Given a fresh copy, when `.claude/settings.json` is read, then it is valid JSON, it names the skills
  marketplace, and it enables the plugin `spec-driven-development`.
- **S2.2** Given a machine where the plugin is installed, when `bash tools/doctor.sh` runs, then it reports every
  check as ok and exits zero.
- **S2.3** Given a machine where the plugin is not installed, when `bash tools/doctor.sh` runs, then it exits
  non-zero and prints the two commands that install the plugin.
- **S3.1** Given a fresh copy, when the `/spec` command file is read, then it names the feature-spec skill, asks for
  the Requirements line, and forbids implementation.
- **S3.2** Given the two subagent files, when the record check runs, then each has `name` and `description`
  frontmatter and neither has an editing tool.
- **S3.3** Given a subagent named `verifier` whose tools include `Edit`, when the record check runs, then it fails
  and names the tool.
- **S4.1** Given a page under `docs/` with no `summary`, or with a link to a file that does not exist, when the
  record check runs, then it fails and names the page.
- **S4.2** Given a spec with no matching progress log, when the record check runs, then it fails and names the spec.
- **S5.1** Given a spec whose scope item has no acceptance scenario, or whose scenario has no verification row, when
  the record check runs, then it fails and names the item.
- **S5.2** Given a spec whose status is past Draft and that still contains a clarification marker, when the record
  check runs, then it fails.
- **S5.3** Given a progress log with a step state outside the four fixed states, when the record check runs, then it
  fails and names the state.
- **S5.4** Given a requirement that no spec cites and that is not marked deferred, when the record check runs, then it
  fails and names the requirement.
- **S5.5** Given the repository as delivered, when `bash tools/ci.sh` runs, then it exits zero.
- **S5.6** Given a page containing text in the format of a credential, when the record check runs, then it fails and
  names the page.
- **S6.1** Given a progress log whose status is not released, when the session-start hook runs, then it prints that
  feature's status line and its waiting decisions.
- **S6.2** Given the command is `git push --force`, `git reset --hard` or `git commit --amend`, when the guard hook
  receives it, then the hook exits 2 with a message; given `git status` or a commit whose message contains the word
  "push", then the hook exits 0.
- **S7.1** Given a fresh copy, when `bash tools/new-project.sh "Field Notes"` runs, then the project name appears in
  `AGENTS.md`, `README.md` and `docs/README.md`, the record check still passes, and a second run is refused.
- **S7.2** Given no argument, when `bash tools/new-project.sh` runs, then it prints its usage and changes nothing.
- **S8.1** Given a fresh copy, when `LICENSE` is read, then it is the MIT license and its copyright line names no
  person.

## Changes to existing behavior

None. The repository is new.

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | The skills are loaded as a plugin from their own repository, not copied into the starter. The owner gives the new person access to that repository. Decided by the owner, 2026-09-28. | [Skills](#skills) |
| D2 | Answers Q1: the starter is stack-neutral; the gate has one marked block where the derived project adds its build and test commands. Built on the recommendation, confirmed by the owner 2026-09-28. | [Gate](#gate) |
| D3 | Answers Q2: Feature 001 stays in derived projects as their first record, so the agent always has a finished spec and log to read for conventions. Built on the recommendation, confirmed by the owner 2026-09-28. | [Naming script](#naming-script) |
| D4 | The starter will be a public repository, so it contains nothing taken from, or naming, anyone's employer, product or customer. Decided by the owner, 2026-09-28. | [Public content](#public-content) |
| D5 | The checker and its tests use the Python standard library only, so the gate runs on a machine with nothing but Python 3 and bash. | [Record check](#record-check) |
| D6 | Answers Q3: the repository carries the MIT license. The copyright line names "the spec-driven-starter authors", because D4 keeps personal names out of the repository. Decided by the owner, 2026-09-28. | [License](#license) |
| D7 | Answers Q4: the repository is called `spec-driven-starter`. Decided by the owner, 2026-09-28. | [Public content](#public-content) |
| D8 | Commits carry the hosting service's no-reply address, not a personal one, because a commit's author address is public. Set for this repository only. Decided by the owner, 2026-09-28. | [Public content](#public-content) |

## Why

The person this is for is starting with Claude Code and wants to build applications spec-first. Today that means
assembling an instruction file, skills, templates and a process by hand, and nothing stops the agent from skipping
the spec when the conversation gets busy.

Projects that stay healthy with a coding agent share a few habits: a short instruction file, a status page that
separates what is verified from what is planned, requirements traced to the tests that prove them, a definition of
ready and of done, and hard stop conditions that forbid inventing an external contract. The spec-driven skills add
the spec, the review round, the progress log and the finish ritual. The starter joins the two and makes the record
mechanically checkable.

## What the person sees

1. They copy the repository and run `bash tools/new-project.sh "<Project name>"`. It prints the files it changed.
2. They run `bash tools/doctor.sh`. It lists what is ready and, for anything missing, the command that fixes it.
3. They open the folder in Claude Code and accept the trust prompt. The session begins with a short status block:
   the features in progress and any decision waiting.
4. They type `/spec <idea>`. The agent writes `docs/features/002-<name>.md` and its progress log, then asks its open
   questions as one numbered list, each with a recommended answer.
5. They answer. The agent records each answer as a numbered decision and shows what changed, until they accept.
6. They type `/build 002`. The agent runs Step 0, then builds one step at a time, updating the log at each milestone
   and running the gate.
7. They type `/status` at any time and get the state of every feature from the logs.
8. They type `/finish 002`. The agent completes the record and opens one pull request.
9. If the record is incomplete at any point, `bash tools/ci.sh` fails and names the file and the rule.

## Design

### Instruction files

`AGENTS.md` is canonical. `CLAUDE.md` contains `@AGENTS.md` and the Claude Code specifics (commands, subagents,
hooks). Every rule in `AGENTS.md` links to the page that owns it.

### Skills

| Part | Holds |
| --- | --- |
| `.claude/settings.json`, `extraKnownMarketplaces` | The marketplace `spec-driven-development-skills`, a GitHub source |
| `.claude/settings.json`, `enabledPlugins` | `spec-driven-development@spec-driven-development-skills` |
| `tools/doctor.sh` | Checks for `git`, `python3`, `bash`, the `claude` command and the installed plugin, then runs the record check |

The plugin supplies the six skills, the `spec-writer` subagent and its own `/spec-driven-development:spec` command.
The skills repository is private, so the plugin installs only for a person who has been given access to it and
whose git can authenticate to GitHub.

### Commands and subagents

| File | Role | May edit |
| --- | --- | --- |
| `.claude/commands/spec.md` | Write the spec with the feature-spec skill and run the review round | Docs only |
| `.claude/commands/build.md` | Build an accepted spec step by step with the log | Yes |
| `.claude/commands/status.md` | Report state from the logs | No |
| `.claude/commands/finish.md` | Finish the record and open the pull request | Yes |
| `.claude/agents/spec-reviewer.md` | Review a spec in a fresh context, return findings | No |
| `.claude/agents/verifier.md` | Run the gate and the spec's verification rows, report counts | No |

### Record

| Page | Owns |
| --- | --- |
| `docs/README.md` | How the docs work: folders, frontmatter, the index |
| `docs/process.md` | The gates, the delivery loop, definition of ready and done, hard stop conditions, evidence, working efficiently |
| `docs/architecture.md` | Standing rules of the codebase, each with the feature that proved it |
| `docs/requirements.md` | Numbered requirements `R<n>`, cited by specs |
| `docs/status.md` | Verified current state, separated from target state |
| `docs/traceability.md` | Generated: requirement to feature to scenario counts |
| `docs/features/_template.md`, `docs/features/_small-change-template.md` | Spec templates |
| `docs/progress/README.md`, `docs/progress/_template.md` | Log format and template |

### Record check

`tools/check_record.py`, standard library only. Exit 0 when clean, 1 on any error. Warnings do not fail. The rules
are listed once, in [Process](../process.md#what-the-record-check-enforces).

### Gate

`tools/ci.sh` runs the record check, the tests under `test/`, a syntax check of the shell scripts, then the block
marked `PROJECT GATES`, empty in the starter. `.github/workflows/ci.yml` runs the same script on pull requests and
on `main`.

### Hooks

| Hook | Script | Behavior |
| --- | --- | --- |
| `SessionStart` | `.claude/hooks/session-status.sh` | Prints each unreleased feature's status line and waiting decisions |
| `PreToolUse`, matcher `Bash` | `.claude/hooks/guard-git.sh` | Exits 2 on force-push, remote branch delete, hard reset, amend, forced clean, forced branch delete |

### Naming script

`tools/new-project.sh "<Name>" ["<One-line description>"]` replaces the starter's name and description in
`AGENTS.md`, `README.md` and `docs/README.md`, writes `.starter-named`, and refuses a second run. It keeps
Feature 001.

### Permissions

`.claude/settings.json` allows the gate and read-only git without a prompt, asks before `git push`, and denies
reading `.env` files and a `secrets/` folder.

### Public content

Everything in the starter is written for it. Examples use invented names. No page names an employer, a product, a
customer, an internal host or a person. The record check's credential rule guards against secrets; the search for
names is done by hand before publishing, because a list of the names to search for would itself disclose them.

### License

`LICENSE` holds the MIT license. The naming script leaves it in place; a derived project may replace it.

### Migration and rollback

None. To remove the setup from a derived project, delete `.claude/`, `AGENTS.md`, `CLAUDE.md` and `tools/`.

## Open questions

None open. Q1 (stack) is answered by D2, Q2 (keeping Feature 001) by D3, Q3 (license) by D6 and Q4 (name) by D7.

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | Confirm the formats used in `.claude/settings.json` (hooks, permissions, marketplace, enabled plugin) against the settings schema that ships with Claude Code | Every key used is in the schema, in the shape used | 2026-09-28, passed against the schema shipped with Claude Code 2.1.280. A summary of the documentation had given a different shape for hooks and for marketplaces; the schema was followed. Not confirmed from the schema: the `CLAUDE_PROJECT_DIR` variable and exit code 2 as the blocking signal, which come from the documentation. |
| E2 | Confirm the plugin's skills are visible to a session on a machine where it is installed | The six skills are listed | 2026-09-28, passed: the session that built this feature listed all six under `spec-driven-development:`. |

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Record check over the delivered tree | `tools/check_record.py` | 2026-09-28, 0 errors, 0 warnings |
| S1.2 | Unit test with a long instruction file | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S2.1 | Test that parses the settings file | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S2.2 | Run the script with a stand-in `claude` command that lists the plugin | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S2.3 | Run the script with a stand-in `claude` command that lists nothing | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S3.1 | Test that reads the command file | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S3.2 | Record check over the delivered tree | `tools/check_record.py` | 2026-09-28, 0 errors, 0 warnings |
| S3.3 | Unit test | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S4.1 | Unit tests, one per defect | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S4.2 | Unit test with an unpaired spec | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S5.1 | Unit tests, one per missing part | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S5.2 | Unit test | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S5.3 | Unit test | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S5.4 | Unit test | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S5.5 | Run the gate on the delivered tree | `tools/ci.sh` | 2026-09-28, gate passed, 58 tests |
| S5.6 | Unit test with a credential assembled at run time | `test/test_check_record.py` | 2026-09-28, `test_check_record.py` 35 passed, 0 failed |
| S6.1 | Run the hook in a temporary tree with one open log and one released log | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S6.2 | Feed the guard the hook input for each command, check the exit code | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S7.1 | Run the script on a copy, run the record check, run the script again | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S8.1 | Test that reads the file | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |
| S7.2 | Run with no argument, compare the tree before and after | `test/test_scripts.py` | 2026-09-28, `test_scripts.py` 23 passed, 0 failed |

**Not tested:** the commands, subagents and hooks inside a live Claude Code session started from a fresh clone
(S3.1 and S6 prove the files and scripts, not that a session loads them); the plugin installing from the private
repository on the new person's machine.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | Design exit criteria run and recorded | |
| 1 | Record folders, templates and standing pages (S4) | 0 |
| 2 | Record check, its tests, the gate and the CI workflow (S5) | 1 |
| 3 | Plugin declaration and the doctor script (S2) | 0 |
| 4 | Instruction files, commands, subagents, settings (S1, S3) | 0, 3 |
| 5 | Hooks (S6) | 4 |
| 6 | Naming script and `README.md` (S7) | 2, 4 |
| 7 | Full gate on the delivered tree, search for names, record finished | 1 to 6 |
| 8 | Owner's answers recorded as decisions, license added (S8) | 7 |

## Implementation record

Built on 2026-09-28, before the owner reviewed the spec, on the owner's instruction to proceed. The review the
same day confirmed both assumed answers, so nothing built on them had to change. What differed from
the first draft, and why:

- **The skills were first copied into the repository, then removed.** The first design carried a copy of the skills
  and a script to refresh it, because the skills repository is private. The owner then decided the starter would
  be public and that the new person would be given access to the skills repository (D1, D4). The copy was deleted
  and the skills now load as a plugin. A public copy would also have published the skills' examples.
- **`tools/doctor.sh` replaced the sync script.** With the skills outside the repository, the new person needs to
  know whether the plugin is installed. The doctor says so and prints the fix.
- **The `/spec` command is the project's own.** The plugin has a command of the same purpose. The project's command
  adds what the plugin cannot know: the Requirements line, the record check and the spec-reviewer subagent.
- **Two script tests depended on the generated page being fresh.** Editing this spec made `docs/traceability.md`
  stale and two tests of the setup scripts failed for that reason alone. The tests now refresh the page in their
  own copy. The record check still fails on a stale page, as intended.
- **E1 changed the settings file.** See [Architecture](../architecture.md#rules-learned-from-features).

- **The license was added after the build**, once the owner chose it (D6, S8).

The record of the build is the [progress log](../progress/001-starter-foundation.md).
