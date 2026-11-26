---
title: Documentation
summary: How the documentation of Power Wheels Parent Takeover is organized, what every page must have, and where each kind of fact lives.
category: General
audience: Developers
tags: [docs, index, frontmatter]
order: 0
---

# Documentation

The documentation of Power Wheels Parent Takeover is the project's record. It is read by people, by the coding agent looking
for the rule it must follow, and by any model given the folder as context. Each fact has one home; other pages link
to it.

## Pages

| Page | Owns |
| --- | --- |
| [Process](process.md) | The four gates, the delivery loop, definition of ready and done, hard stop conditions, what the record check enforces |
| [Architecture](architecture.md) | Layout, boundaries and the rules each feature proved |
| [Requirements](requirements.md) | The numbered requirements that specs cite |
| [Status](status.md) | What is verified to work now, with evidence |
| [Traceability](traceability.md) | Generated: requirement to feature to scenario counts |
| [System specification](system/README.md) | The drive-by-wire system: architecture, hardware interfaces, safety, verification, plan, risks |
| [Test procedures](test-procedures/README.md) | Reviewed procedures for every bench, wheels-up and ground test |
| [features/](features/) | One spec per feature, `NNN-name.md`, written before the code |
| [progress/](progress/README.md) | One progress log per feature, same name as its spec |

## Folders

| Folder | Category | Holds |
| --- | --- | --- |
| `docs/` | General, Architecture | Standing pages |
| `docs/system/` | System | The system specification |
| `docs/test-procedures/` | Test Procedures | Test procedures TP-NNN and their template |
| `docs/features/` | Feature Specs | Specs and small change records |
| `docs/progress/` | Progress | Progress logs |
| `docs/guides/` | User Guides | How to use the product; created by the first feature that has a user |

## Rules for every page

1. Frontmatter with `title`, `summary`, `category`, `audience` and `tags`. The summary is one sentence.
2. One audience per page.
3. Headings are stable, because links point at them.
4. Links between pages are relative.
5. No secrets and no values that belong to one environment: no passwords, tokens, connection strings, internal
   hosts or personal data.
6. A page whose file name starts with `_` is a template. The record check skips it.

The docs-authoring skill carries the full guidance. `python3 tools/check_record.py` enforces rules 1, 4 and 5.
