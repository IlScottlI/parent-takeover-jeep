"""Tests of the hooks, the setup scripts and the files Claude Code reads."""

from __future__ import annotations

import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUARD = ROOT / ".claude/hooks/guard-git.sh"
STATUS = ROOT / ".claude/hooks/session-status.sh"
PLUGIN = "spec-driven-development@spec-driven-development-skills"

OPEN_LOG = """# Feature 002 progress: Notes

**Status:** Step 1 in progress; waiting on Q1.

## Waiting on a decision

- **Q1:** may a note be empty? Owner decides. Recommended: no.

## Log

- 2026-01-01 09:00 Started.
"""

RELEASED_LOG = """# Feature 001 progress: Foundation

**Status:** Released in 0.1.0.

## Waiting on a decision

- Nothing waiting.
"""


def run(command: list[str], **options) -> subprocess.CompletedProcess:
    return subprocess.run(command, capture_output=True, text=True, check=False, **options)


def snapshot(folder: Path) -> dict[str, bytes]:
    return {
        page.relative_to(folder).as_posix(): page.read_bytes()
        for page in sorted(folder.rglob("*"))
        if page.is_file()
    }


class TemporaryCopy(unittest.TestCase):
    """A copy of the repository that a script may change."""

    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.copy = Path(folder.name) / "project"
        shutil.copytree(
            ROOT,
            self.copy,
            ignore=shutil.ignore_patterns(".git", "__pycache__", ".starter-named"),
        )
        # The generated page is refreshed, so these tests fail for what they
        # test and not because a spec was edited a moment ago.
        refresh = run([sys.executable, str(self.copy / "tools/check_record.py"), "--write"])
        self.assertEqual(refresh.returncode, 0, refresh.stdout)


class Settings(unittest.TestCase):
    def setUp(self) -> None:
        self.settings = json.loads((ROOT / ".claude/settings.json").read_text(encoding="utf-8"))

    def test_s2_1_the_plugin_is_declared_and_enabled(self) -> None:
        marketplace = self.settings["extraKnownMarketplaces"]["spec-driven-development-skills"]
        self.assertEqual(marketplace["source"]["source"], "github")
        self.assertIn("/", marketplace["source"]["repo"])
        self.assertIs(self.settings["enabledPlugins"][PLUGIN], True)

    def test_every_hook_names_a_script_that_exists(self) -> None:
        for event, groups in self.settings["hooks"].items():
            for group in groups:
                for hook in group["hooks"]:
                    self.assertEqual(hook["type"], "command", event)
                    name = hook["command"].split(".claude/hooks/")[1].rstrip('"')
                    self.assertTrue((ROOT / ".claude/hooks" / name).is_file(), name)

    def test_the_guard_runs_before_bash(self) -> None:
        matchers = [group.get("matcher") for group in self.settings["hooks"]["PreToolUse"]]
        self.assertIn("Bash", matchers)

    def test_pushing_asks_and_secrets_are_denied(self) -> None:
        self.assertIn("Bash(git push *)", self.settings["permissions"]["ask"])
        self.assertIn("Read(./.env)", self.settings["permissions"]["deny"])
        self.assertFalse([rule for rule in self.settings["permissions"]["allow"] if "push" in rule])


class Commands(unittest.TestCase):
    def test_s3_1_the_spec_command_forbids_implementation(self) -> None:
        text = (ROOT / ".claude/commands/spec.md").read_text(encoding="utf-8")
        self.assertIn("feature-spec skill", text)
        self.assertIn("Requirements line", text)
        self.assertIn("Do not implement anything", text)
        self.assertIn("$ARGUMENTS", text)

    def test_the_four_commands_exist(self) -> None:
        for name in ("spec", "build", "status", "finish"):
            self.assertTrue((ROOT / ".claude/commands" / f"{name}.md").is_file(), name)


class License(unittest.TestCase):
    def test_s8_1_the_license_is_mit_and_names_no_person(self) -> None:
        text = (ROOT / "LICENSE").read_text(encoding="utf-8")
        lines = text.splitlines()
        self.assertEqual(lines[0], "MIT License")
        # The starter names "the spec-driven-starter authors"; a derived project may replace it (Feature 001 D6). This
        # project names its owner's GitHub handle, chosen 2026-11-26 for the public snapshot: a handle, not a name.
        self.assertRegex(lines[2], r"^Copyright \(c\) \d{4} (the spec-driven-starter authors|IlScottlI)$")
        self.assertIn("Permission is hereby granted, free of charge", text)
        self.assertIn('THE SOFTWARE IS PROVIDED "AS IS"', text)


class Doctor(TemporaryCopy):
    def doctor(self, plugins: str) -> subprocess.CompletedProcess:
        tools = self.copy.parent / "bin"
        tools.mkdir()
        stand_in = tools / "claude"
        stand_in.write_text(
            "#!/usr/bin/env bash\n"
            'if [[ "$1" == "--version" ]]; then echo "0.0.0 (stand-in)"; exit 0; fi\n'
            f'if [[ "$1 $2" == "plugin list" ]]; then printf "%s\\n" "{plugins}"; exit 0; fi\n'
            "exit 1\n",
            encoding="utf-8",
        )
        stand_in.chmod(stand_in.stat().st_mode | stat.S_IXUSR)
        environment = dict(os.environ, PATH=f"{tools}{os.pathsep}{os.environ['PATH']}")
        return run(["bash", str(self.copy / "tools/doctor.sh")], env=environment)

    def test_s2_2_a_ready_machine_passes(self) -> None:
        (self.copy / ".starter-named").write_text("Field Notes\n", encoding="utf-8")
        result = self.doctor(f"  {PLUGIN}  enabled")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("missing", result.stdout)
        self.assertIn("ok       plugin spec-driven-development", result.stdout)
        self.assertIn("Ready.", result.stdout)

    def test_s2_3_a_machine_without_the_plugin_fails_and_says_how_to_fix_it(self) -> None:
        (self.copy / ".starter-named").write_text("Field Notes\n", encoding="utf-8")
        result = self.doctor("No plugins installed.")
        self.assertEqual(result.returncode, 1)
        self.assertIn("missing  plugin spec-driven-development", result.stdout)
        self.assertIn("claude plugin marketplace add ", result.stdout)
        self.assertIn(f"claude plugin install {PLUGIN}", result.stdout)

    def test_a_project_without_a_name_is_reported(self) -> None:
        result = self.doctor(f"  {PLUGIN}  enabled")
        self.assertEqual(result.returncode, 1)
        self.assertIn("missing  project name", result.stdout)

    def test_the_doctor_changes_nothing(self) -> None:
        before = snapshot(self.copy)
        self.doctor("No plugins installed.")
        self.assertEqual(snapshot(self.copy), before)


class SessionStatus(unittest.TestCase):
    def status(self, logs: dict[str, str]) -> subprocess.CompletedProcess:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        progress = Path(folder.name) / "docs/progress"
        progress.mkdir(parents=True)
        for name, text in logs.items():
            (progress / name).write_text(text, encoding="utf-8")
        environment = dict(os.environ, CLAUDE_PROJECT_DIR=folder.name)
        return run(["bash", str(STATUS)], env=environment, input="{}")

    def test_s6_1_an_open_feature_is_printed_with_its_waiting_decisions(self) -> None:
        result = self.status({"001-foundation.md": RELEASED_LOG, "002-notes.md": OPEN_LOG})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Feature 002 progress: Notes", result.stdout)
        self.assertIn("Status: Step 1 in progress; waiting on Q1.", result.stdout)
        self.assertIn("may a note be empty?", result.stdout)

    def test_s6_1_a_released_feature_is_not_printed(self) -> None:
        result = self.status({"001-foundation.md": RELEASED_LOG, "002-notes.md": OPEN_LOG})
        self.assertNotIn("Feature 001", result.stdout)

    def test_no_open_feature_says_how_to_start_one(self) -> None:
        result = self.status({"001-foundation.md": RELEASED_LOG})
        self.assertEqual(result.returncode, 0)
        self.assertIn("No feature is open", result.stdout)

    def test_the_readme_of_the_folder_is_not_a_log(self) -> None:
        result = self.status({"README.md": OPEN_LOG, "_template.md": OPEN_LOG})
        self.assertIn("No feature is open", result.stdout)


class GuardGit(unittest.TestCase):
    def guard(self, command: str) -> subprocess.CompletedProcess:
        hook_input = json.dumps({"tool_name": "Bash", "tool_input": {"command": command}})
        return run(["bash", str(GUARD)], input=hook_input)

    def test_s6_2_commands_that_rewrite_history_are_blocked(self) -> None:
        for command in (
            "git push --force",
            "git push -f origin main",
            "git push origin main --force-with-lease",
            "git push -uf origin feature/002-notes",
            "git push origin --delete feature/002-notes",
            "git reset --hard",
            "git reset --hard HEAD~1",
            "git commit --amend --no-edit",
            "git commit -m 'fix' --amend",
            "git clean -fd",
            "git clean -xdf",
            "git branch -D feature/002-notes",
            "git -C /tmp/project push --force",
            "cd project && git reset --hard origin/main",
            "git add . && git commit --amend",
        ):
            with self.subTest(command=command):
                result = self.guard(command)
                self.assertEqual(result.returncode, 2, command)
                self.assertIn("Blocked:", result.stderr)

    def test_s6_2_ordinary_commands_pass(self) -> None:
        for command in (
            "git status",
            "git status --short",
            "git push",
            "git push -u origin feature/002-notes",
            "git push origin fix-f",
            "git commit -m 'explain why we never push --force'",
            "git commit -m 'reset --hard is blocked by the hook'",
            "git reset HEAD notes.md",
            "git clean -n",
            "git branch -d feature/002-notes",
            "git log --oneline -5",
            "git diff --stat",
            "ls -la",
            "python3 tools/check_record.py --write",
            "grep -rn 'git push --force' docs && git status",
        ):
            with self.subTest(command=command):
                result = self.guard(command)
                self.assertEqual(result.returncode, 0, f"{command}: {result.stderr}")

    def test_input_that_is_not_json_passes(self) -> None:
        self.assertEqual(run(["bash", str(GUARD)], input="not json").returncode, 0)
        self.assertEqual(run(["bash", str(GUARD)], input="").returncode, 0)

    def test_a_tool_other_than_bash_passes(self) -> None:
        hook_input = json.dumps({"tool_name": "Read", "tool_input": {"file_path": "README.md"}})
        self.assertEqual(run(["bash", str(GUARD)], input=hook_input).returncode, 0)


class NewProject(TemporaryCopy):
    def name(self, *arguments: str) -> subprocess.CompletedProcess:
        return run(["bash", str(self.copy / "tools/new-project.sh"), *arguments])

    @unittest.skipIf(
        (ROOT / ".starter-named").exists(),
        "this copy is already named, so first-time naming cannot be tested here; it is tested in the starter",
    )
    def test_s7_1_the_project_is_named_once(self) -> None:
        result = self.name("Field Notes", "Notes taken in the field, kept in one place.")
        self.assertEqual(result.returncode, 0, result.stderr)
        for relative in ("AGENTS.md", "README.md", "docs/README.md"):
            text = (self.copy / relative).read_text(encoding="utf-8")
            self.assertIn("Field Notes", text, relative)
            self.assertNotIn("Spec-Driven Starter", text, relative)
        self.assertIn("Notes taken in the field", (self.copy / "README.md").read_text(encoding="utf-8"))
        self.assertEqual((self.copy / ".starter-named").read_text(encoding="utf-8"), "Field Notes\n")

        check = run([sys.executable, str(self.copy / "tools/check_record.py")])
        self.assertEqual(check.returncode, 0, check.stdout)

        before = snapshot(self.copy)
        again = self.name("Something Else")
        self.assertEqual(again.returncode, 1)
        self.assertIn("already named", again.stderr)
        self.assertEqual(snapshot(self.copy), before)

    def test_s7_1_feature_001_is_kept(self) -> None:
        self.name("Field Notes")
        self.assertTrue((self.copy / "docs/features/001-starter-foundation.md").is_file())
        self.assertTrue((self.copy / "docs/progress/001-starter-foundation.md").is_file())

    def test_s7_2_no_argument_prints_the_usage_and_changes_nothing(self) -> None:
        before = snapshot(self.copy)
        for arguments in ((), ("",), ("   ",)):
            with self.subTest(arguments=arguments):
                result = self.name(*arguments)
                self.assertEqual(result.returncode, 2)
                self.assertIn("Usage:", result.stderr)
                self.assertEqual(snapshot(self.copy), before)

    def test_a_name_that_would_break_a_link_is_refused(self) -> None:
        before = snapshot(self.copy)
        result = self.name("Notes](http://example.invalid)")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(snapshot(self.copy), before)


if __name__ == "__main__":
    unittest.main()
