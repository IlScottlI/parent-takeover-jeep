"""Tests of tools/check_record.py. Each builds a small valid record, breaks one thing, and reads the report."""

from __future__ import annotations

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import check_record  # noqa: E402

PAGE = """---
title: {title}
summary: One sentence about {title}.
category: General
audience: Developers
tags: [example]
---

# {title}

{body}
"""

REQUIREMENTS = """### R1 - Notes are kept

A note that was saved can be read again.
"""

SPEC = """---
title: "Feature 001: Notes"
summary: A person can save a note.
category: Feature Specs
audience: Developers
tags: [notes]
---

# Feature 001: Notes

**Status:** Draft, 2026-01-01.
**Progress:** [log](../progress/001-notes.md).
**Requirements:** R1.

**In one sentence:** save a note and read it again.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | A note can be saved | P1 |
| S2 | A note can be read | P1 |

**Not in scope:**

- Sharing a note.

## Acceptance scenarios

- **S1.1** Given a title, when I save, then the note is stored.
- **S2.1** Given a stored note, when I open it, then I see its text.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Unit test | `test_notes.py` | 3 passed, 0 failed |
| S2.1 | Unit test | `test_notes.py` | Pending |
"""

LOG = """---
title: "Feature 001 progress: Notes"
summary: Where Feature 001 stands.
category: Progress
audience: Developers
tags: [progress]
---

# Feature 001 progress: Notes

**Status:** Step 1 in progress.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria | Done | 09:00 | 09:05 | 5 min | None required |
| 1 | Save a note | In progress | 09:05 | | | |
| 2 | Read a note | Not started | | | | |

## Waiting on a decision

- Nothing waiting.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |

## Log

- 2026-01-01 09:00 Started.
"""

CHANGE = """---
title: "Change 002: Trim the title"
summary: A saved title has no spaces around it.
category: Feature Specs
audience: Developers
tags: [notes, fix]
---

# Change 002: Trim the title

**Status:** Draft, 2026-01-02.

## Acceptance scenarios

- **1** Given a title with spaces around it, when I save, then the spaces are gone.

## Verification

| Scenario | How | Where | Result |
| --- | --- | --- | --- |
| 1 | Unit test | `test_notes.py` | Pending |
"""

REVIEWER = """---
name: verifier
description: Runs the checks and reports.
tools: Read, Grep, Bash
---

You verify.
"""


class RecordCase(unittest.TestCase):
    """A valid record in a temporary folder, for one test to break."""

    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.write("AGENTS.md", "# Project\n\nRead [the docs](docs/README.md).\n")
        self.write("CLAUDE.md", "@AGENTS.md\n")
        self.write("docs/README.md", PAGE.format(title="Documentation", body="See [requirements](requirements.md)."))
        self.write("docs/requirements.md", PAGE.format(title="Requirements", body=REQUIREMENTS))
        self.write("docs/features/001-notes.md", SPEC)
        self.write("docs/progress/001-notes.md", LOG)
        self.write(".claude/agents/verifier.md", REVIEWER)
        check_record.write_traceability(self.root)

    def write(self, relative: str, text: str) -> None:
        page = self.root / relative
        page.parent.mkdir(parents=True, exist_ok=True)
        page.write_text(text, encoding="utf-8")

    def replace(self, relative: str, old: str, new: str) -> None:
        page = self.root / relative
        text = page.read_text(encoding="utf-8")
        self.assertIn(old, text, "the test's own fixture changed")
        page.write_text(text.replace(old, new), encoding="utf-8")

    def check(self, regenerate: bool = True) -> check_record.Report:
        if regenerate:
            check_record.write_traceability(self.root)
        return check_record.check(self.root)

    def assert_error(self, report: check_record.Report, *parts: str) -> None:
        for line in report.errors:
            if all(part in line for part in parts):
                return
        self.fail(f"no error containing {parts}; errors were {report.errors}")


class ValidRecord(RecordCase):
    def test_a_valid_record_has_no_findings(self) -> None:
        report = self.check()
        self.assertEqual(report.errors, [])
        self.assertEqual(report.warnings, [])

    def test_a_small_change_record_is_accepted(self) -> None:
        self.write("docs/features/002-trim-the-title.md", CHANGE)
        self.write("docs/progress/002-trim-the-title.md", LOG.replace("001", "002"))
        self.assertEqual(self.check().errors, [])

    def test_main_exits_zero_when_clean_and_one_when_not(self) -> None:
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            self.assertEqual(check_record.main(["--root", str(self.root)]), 0)
            (self.root / "docs/progress/001-notes.md").unlink()
            self.assertEqual(check_record.main(["--root", str(self.root)]), 1)
        self.assertIn("record check: 0 errors", printed.getvalue())
        self.assertIn("ERROR docs/features/001-notes.md", printed.getvalue())


class InstructionFile(RecordCase):
    def test_s1_1_a_broken_link_in_the_instruction_file_is_an_error(self) -> None:
        self.write("AGENTS.md", "# Project\n\nRead [the rules](docs/rules.md).\n")
        self.assert_error(self.check(), "AGENTS.md", "missing file", "docs/rules.md")

    def test_s1_1_a_missing_import_is_an_error(self) -> None:
        self.write("CLAUDE.md", "@INSTRUCTIONS.md\n")
        self.assert_error(self.check(), "CLAUDE.md", "import of missing file")

    def test_s1_2_a_long_instruction_file_is_a_warning(self) -> None:
        self.write("AGENTS.md", "# Project\n" + "- a rule\n" * 70)
        report = self.check()
        self.assertEqual(report.errors, [])
        self.assertEqual(len(report.warnings), 1)
        self.assertIn("AGENTS.md", report.warnings[0])
        self.assertIn("71 lines", report.warnings[0])


class Subagents(RecordCase):
    def test_s3_3_a_review_agent_with_an_editing_tool_is_an_error(self) -> None:
        self.replace(".claude/agents/verifier.md", "Read, Grep, Bash", "Read, Edit, Bash")
        self.assert_error(self.check(), "verifier.md", "must not have the Edit tool")

    def test_s3_3_a_review_agent_with_no_tools_line_is_an_error(self) -> None:
        self.replace(".claude/agents/verifier.md", "tools: Read, Grep, Bash\n", "")
        self.assert_error(self.check(), "verifier.md", "must list its tools")

    def test_a_subagent_without_a_description_is_an_error(self) -> None:
        self.replace(".claude/agents/verifier.md", "description: Runs the checks and reports.\n", "")
        self.assert_error(self.check(), "verifier.md", "no description")

    def test_a_command_without_a_description_is_an_error(self) -> None:
        self.write(".claude/commands/go.md", "Do the thing.\n")
        self.assert_error(self.check(), "commands/go.md", "no description")


class Pages(RecordCase):
    def test_s4_1_a_page_without_a_summary_is_an_error(self) -> None:
        self.replace("docs/README.md", "summary: One sentence about Documentation.\n", "")
        self.assert_error(self.check(), "docs/README.md", "no summary")

    def test_s4_1_a_page_without_frontmatter_is_an_error(self) -> None:
        self.write("docs/guide.md", "# Guide\n")
        self.assert_error(self.check(), "docs/guide.md", "no frontmatter")

    def test_s4_1_a_link_to_a_missing_file_is_an_error(self) -> None:
        self.replace("docs/README.md", "(requirements.md)", "(requirement.md)")
        self.assert_error(self.check(), "docs/README.md", "missing file")

    def test_s4_1_a_link_to_a_missing_heading_is_an_error(self) -> None:
        self.replace("docs/README.md", "(requirements.md)", "(requirements.md#r9---nothing)")
        self.assert_error(self.check(), "docs/README.md", "missing heading")

    def test_a_link_to_a_heading_that_exists_is_accepted(self) -> None:
        self.replace("docs/README.md", "(requirements.md)", "(requirements.md#r1---notes-are-kept)")
        self.assertEqual(self.check().errors, [])

    def test_links_inside_code_and_in_templates_are_not_checked(self) -> None:
        body = "Write `[guide](missing.md)`.\n\n```markdown\n[guide](also-missing.md)\n```"
        self.write("docs/howto.md", PAGE.format(title="How to", body=body))
        self.write("docs/features/_template.md", "[log](../progress/NNN-name.md)\n")
        self.assertEqual(self.check().errors, [])

    def test_s4_2_a_spec_without_a_log_is_an_error(self) -> None:
        (self.root / "docs/progress/001-notes.md").unlink()
        self.assert_error(self.check(), "docs/features/001-notes.md", "no progress log")

    def test_s4_2_a_log_without_a_spec_is_an_error(self) -> None:
        self.write("docs/progress/003-search.md", LOG.replace("001", "003"))
        self.assert_error(self.check(), "docs/progress/003-search.md", "no spec")

    def test_a_number_used_twice_is_an_error(self) -> None:
        self.write("docs/features/001-other.md", SPEC)
        self.write("docs/progress/001-other.md", LOG)
        self.assert_error(self.check(), "001-other.md", "number 001 is also used")


class Specs(RecordCase):
    def test_s5_1_a_scope_item_without_a_scenario_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "- **S2.1** Given a stored note, when I open it, then I see its text.\n", "")
        self.replace("docs/features/001-notes.md", "| S2.1 | Unit test | `test_notes.py` | Pending |\n", "")
        self.assert_error(self.check(), "scope item S2 has no acceptance scenario")

    def test_s5_1_a_scenario_without_a_verification_row_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "| S2.1 | Unit test | `test_notes.py` | Pending |\n", "")
        self.assert_error(self.check(), "scenario S2.1 has no row")

    def test_s5_1_a_scenario_for_an_item_outside_scope_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "- **S2.1**", "- **S9.1**")
        report = self.check()
        self.assert_error(report, "cites S9, which is not in Scope")
        self.assert_error(report, "scope item S2 has no acceptance scenario")

    def test_s5_1_a_spec_without_not_in_scope_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "**Not in scope:**\n\n- Sharing a note.\n", "")
        self.assert_error(self.check(), "no **Not in scope:** list")

    def test_s5_1_a_spec_without_a_requirements_line_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "**Requirements:** R1.\n", "")
        self.assert_error(self.check(), "no **Requirements:** line")

    def test_one_verification_row_may_prove_two_scenarios(self) -> None:
        self.replace("docs/features/001-notes.md", "| S1.1 | Unit test", "| S1.1, S2.1 | Unit test")
        self.replace("docs/features/001-notes.md", "| S2.1 | Unit test | `test_notes.py` | Pending |\n", "")
        self.assertEqual(self.check().errors, [])

    def test_s5_2_a_marker_in_an_accepted_spec_is_an_error(self) -> None:
        marker = check_record.CLARIFICATION_MARKER + ": who may share?]"
        self.replace("docs/features/001-notes.md", "- Sharing a note.", f"- Sharing a note. {marker}")
        self.assertEqual(self.check().errors, [], "a marker is allowed in a draft")
        self.replace("docs/features/001-notes.md", "**Status:** Draft, 2026-01-01.", "**Status:** Reviewed and accepted, 2026-01-03.")
        self.assert_error(self.check(), "clarification marker")

    def test_s5_3_a_state_outside_the_four_is_an_error(self) -> None:
        self.replace("docs/progress/001-notes.md", "| In progress |", "| Mostly done |")
        self.assert_error(self.check(), "docs/progress/001-notes.md", "step 1", "'Mostly done'")

    def test_a_log_without_a_waiting_section_is_an_error(self) -> None:
        self.replace("docs/progress/001-notes.md", "## Waiting on a decision\n\n- Nothing waiting.\n", "")
        self.assert_error(self.check(), "no Waiting on a decision section")

    def test_s5_4_a_requirement_nobody_cites_is_an_error(self) -> None:
        self.replace("docs/requirements.md", REQUIREMENTS, REQUIREMENTS + "\n### R2 - Notes are searchable\n\nA note can be found.\n")
        self.assert_error(self.check(), "docs/requirements.md", "R2", "cited by no spec")

    def test_s5_4_a_deferred_requirement_is_accepted(self) -> None:
        deferred = "\n### R2 - Notes are searchable\n\n**Deferred:** after the first release.\n"
        self.replace("docs/requirements.md", REQUIREMENTS, REQUIREMENTS + deferred)
        self.assertEqual(self.check().errors, [])

    def test_s5_4_a_cited_requirement_that_does_not_exist_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "**Requirements:** R1.", "**Requirements:** R1, R7.")
        self.assert_error(self.check(), "cites R7")


class Traceability(RecordCase):
    def test_a_stale_traceability_page_is_an_error(self) -> None:
        self.replace("docs/features/001-notes.md", "| S2.1 | Unit test | `test_notes.py` | Pending |", "| S2.1 | Unit test | `test_notes.py` | 2 passed, 0 failed |")
        self.assert_error(self.check(regenerate=False), "docs/traceability.md", "out of date")
        self.assertEqual(self.check(regenerate=True).errors, [])

    def test_the_page_counts_scenarios_and_results(self) -> None:
        text = (self.root / "docs/traceability.md").read_text(encoding="utf-8")
        self.assertIn("| R1 | Notes are kept | [Feature 001: Notes](features/001-notes.md) | Draft | 2 | 1 |", text)


class Secrets(RecordCase):
    def test_s5_6_text_in_the_format_of_a_credential_is_an_error(self) -> None:
        # Assembled here so that this file never holds the format itself.
        credential = "gh" + "p_" + "a1B2" * 9
        self.write("docs/howto.md", PAGE.format(title="How to", body=f"Use the token {credential}."))
        self.assert_error(self.check(), "docs/howto.md", "looks like a secret")

    def test_s5_6_a_private_key_header_is_an_error(self) -> None:
        header = "-----BEGIN " + "RSA PRIVATE" + " KEY-----"
        self.write("docs/howto.md", PAGE.format(title="How to", body=header))
        self.assert_error(self.check(), "docs/howto.md", "private key")


if __name__ == "__main__":
    unittest.main()
