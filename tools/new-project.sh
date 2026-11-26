#!/usr/bin/env bash
# Names the project made from the starter. Runs once.
#
# Usage: bash tools/new-project.sh "<Project name>" ["<One-line description>"]
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
marker="${repo_root}/.starter-named"

if [[ $# -lt 1 || -z "${1// /}" ]]; then
  printf 'Usage: bash tools/new-project.sh "<Project name>" ["<One-line description>"]\n' >&2
  exit 2
fi
if [[ -f "${marker}" ]]; then
  printf 'new-project: already named "%s"; nothing was changed\n' "$(head -n 1 "${marker}")" >&2
  exit 1
fi

# The texts are passed through the environment, so no character in them is
# read as part of a pattern or a command.
PROJECT_NAME="$1" PROJECT_DESCRIPTION="${2:-}" REPO_ROOT="${repo_root}" python3 - <<'PY'
import os
import sys
from pathlib import Path

STARTER_NAME = "Spec-Driven Starter"
STARTER_DESCRIPTION = "A starting point for applications built spec-first with Claude Code."
FILES = ("AGENTS.md", "README.md", "docs/README.md")

root = Path(os.environ["REPO_ROOT"])
name = " ".join(os.environ["PROJECT_NAME"].split())
description = " ".join(os.environ["PROJECT_DESCRIPTION"].split())
if any(character in name for character in "[]()|`<>"):
    sys.exit('new-project: the name cannot contain any of [ ] ( ) | ` < >; nothing was changed')

pages = {}
for relative in FILES:
    page = root / relative
    if not page.is_file():
        sys.exit(f"new-project: {relative} not found; nothing was changed")
    text = page.read_text(encoding="utf-8")
    if STARTER_NAME not in text:
        sys.exit(f"new-project: {relative} does not mention the starter's name; nothing was changed")
    text = text.replace(STARTER_NAME, name)
    if description:
        text = text.replace(STARTER_DESCRIPTION, description)
    pages[page] = text

for page, text in pages.items():
    page.write_text(text, encoding="utf-8")
    print(f"changed {page.relative_to(root).as_posix()}")
(root / ".starter-named").write_text(name + "\n", encoding="utf-8")
print("wrote   .starter-named")
PY

printf '\nNamed. Next: bash tools/doctor.sh\n'
