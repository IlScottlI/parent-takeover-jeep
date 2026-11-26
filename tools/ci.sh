#!/usr/bin/env bash
# The gate. One command, the same locally and in CI.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${repo_root}"

printf '== record check\n'
python3 tools/check_record.py

printf '== tests of the tools\n'
python3 -m unittest discover -s test -p 'test_*.py'

printf '== shell syntax\n'
shopt -s nullglob
for script in tools/*.sh .claude/hooks/*.sh; do
  bash -n "${script}"
  printf 'ok %s\n' "${script}"
done

# >>> PROJECT GATES
# Add the project's build, lint and test commands here, one per line.
# A command that fails must exit non-zero, so the gate fails with it.
# <<< PROJECT GATES

printf 'gate: passed\n'
