---
title: Architecture
summary: The standing rules of this codebase, where things live, and the lessons each feature proved.
category: Architecture
audience: Developers
tags: [architecture, rules, layout, lessons]
order: 2
---

# Architecture

This page holds the rules of the codebase that outlive a single feature. The product's design lives in the
[system specification](system/README.md). A rule learned while building or verifying a feature is written here as
one sentence in the imperative, naming the feature that proved it. The feature's spec keeps the evidence; this page
keeps the rule.

## Layout

| Path | Holds | Changed by |
| --- | --- | --- |
| `AGENTS.md`, `CLAUDE.md` | The agent's instructions; `CLAUDE.md` imports `AGENTS.md` | The owner, or a spec that changes the process |
| `.claude/settings.json` | The skills plugin, permissions and hooks | A spec |
| `.claude/agents/`, `.claude/commands/` | Subagents and slash commands | A spec |
| `.claude/hooks/` | Session status and the git guard | A spec |
| `docs/` | The record and the standing pages | Every feature |
| `tools/` | The gate, the record check and the setup scripts | A spec |
| `test/` | Tests of the tools | With the tool they test |

The application's own folders are added by the feature that introduces them, and listed here in the same pull
request. Feature 003 plans `firmware/` (see its spec).

## Boundaries

- The skills are not in this repository. They load from the plugin `spec-driven-development`, declared in
  `.claude/settings.json`. A change to a skill is made in the skills repository
  ([Feature 001](features/001-starter-foundation.md), D1).
- `docs/traceability.md` is generated. Change [requirements](requirements.md) or a spec and run
  `python3 tools/check_record.py --write`.
- The record check uses the Python standard library only, so the gate needs nothing installed
  ([Feature 001](features/001-starter-foundation.md), D5).
- The project's build, lint and test commands are added to `tools/ci.sh` inside the block marked `PROJECT GATES`,
  so one command remains the whole gate.
- The repository is private but written as if it could be made public. No page, example, test or commit message
  holds a secret or names an employer, anything work-related, an internal host or a family member. Naming the
  vehicle and parts it is built from (for example Power Wheels, ESP32, a servo model) is allowed
  ([Feature 001](features/001-starter-foundation.md), D4, narrowed when this project was made from the starter).

## Rules learned from features

| Rule | Proved by |
| --- | --- |
| Confirm a tool's configuration format against the schema the tool ships, not against a summary of its documentation. A summary gave the wrong shape for two settings. | [Feature 001](features/001-starter-foundation.md), E1 |
| Drive the CrowPanel 7.0 V3.0 RGB panel at 15 MHz with the LVGL draw buffer in internal RAM when using Arduino-ESP32 2.0 and LovyanGFX 1.1; 24 MHz with PSRAM draw buffers streaks. | [TP-003](test-procedures/TP-003-live-sensor-visualization.md#run-record), run 1 |
| Assume that opening B1's CH340 serial port restarts B1; a tool that opens it must expect one restart, and nothing on the vehicle may depend on a console never being opened. | [TP-001](test-procedures/TP-001-vehicle-controller-bring-up.md), RK19 |
| Open evidence logs line-buffered; Python 3.14 holds about 128 KB before writing a file, so a crash or kill can lose minutes of a slow log. | TP-003 run 2 |
| When several interfaces share one state, publish the state a request produced before releasing that request's answer; otherwise a client can be told "done" and then see the old state. | [Feature 006](features/006-bench-web-dashboard.md), concurrency test |
| Check a test procedure number against the numbers other specs have reserved before using it; Feature 003 reserves TP-004 to TP-007. | [Feature 005](features/005-touchscreen-steering-calibration.md), TP-004 renumbered TP-008 |
| Judge signal stability on filtered values, not single ADC samples; single samples spike to 2.4 % of full scale while 50 ms means stay within 0.4 %. | [TP-002](test-procedures/TP-002-potentiometer-adc-bench.md), run 1a (preliminary) |
| When a workstation tool and firmware share a line protocol, test the tool's lines against the firmware's own parser and formatter, built on the host; two hand-written copies of one format drift without a test noticing. | [Feature 007](features/007-bench-steering-loop.md), E2 |
