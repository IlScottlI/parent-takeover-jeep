#!/usr/bin/env bash
# PreToolUse hook for Bash. Blocks git commands that rewrite history or discard
# work (docs/requirements.md, R5). Reads the hook input as JSON on stdin and
# exits 2 with a message to block; exits 0 to let the command through.
set -uo pipefail

# Without Python the command cannot be read; the permission prompt still applies.
command -v python3 >/dev/null 2>&1 || exit 0

HOOK_INPUT="$(cat)" python3 - <<'PY'
import json
import os
import re
import sys

try:
    command = json.loads(os.environ.get("HOOK_INPUT", "")).get("tool_input", {}).get("command", "")
except (ValueError, AttributeError):
    sys.exit(0)
if not isinstance(command, str):
    sys.exit(0)

# "git", then any -c/-C options, then the subcommand and its arguments up to
# the end of that command. A word inside a commit message is not a subcommand.
GIT = r"\bgit(?:\s+-[cC]\s+\S+)*\s+"
ARGS = r"(?:\s+[^|;&\n]*?)?"
FORCE = r"\s(?:--force(?:-with-lease)?(?:=\S+)?|-[a-zA-Z]*f[a-zA-Z]*)(?=\s|$)"
RULES = (
    ("force-push", GIT + r"push\b" + ARGS + FORCE),
    ("push that deletes a remote branch", GIT + r"push\b" + ARGS + r"\s--delete(?=\s|$)"),
    ("hard reset", GIT + r"reset\b" + ARGS + r"\s--hard(?=\s|$)"),
    ("amend", GIT + r"commit\b" + ARGS + r"\s--amend(?=\s|$)"),
    ("clean that deletes untracked files", GIT + r"clean\b" + ARGS + FORCE),
    ("forced branch delete", GIT + r"branch\b" + ARGS + r"\s-D(?=\s|$)"),
)

for name, pattern in RULES:
    if re.search(pattern, command):
        sys.stderr.write(
            f"Blocked: {name}. This repository does not rewrite history or discard work "
            "(AGENTS.md, Don't). Make a new commit instead, or ask the owner to run the "
            "command themselves.\n"
        )
        sys.exit(2)
sys.exit(0)
PY
