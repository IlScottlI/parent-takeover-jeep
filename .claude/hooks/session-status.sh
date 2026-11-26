#!/usr/bin/env bash
# SessionStart hook. Prints where the work stands, from the progress logs, so
# the agent starts every session knowing which features are open and what is
# waiting on the owner. What it prints is added to the session's context.
set -uo pipefail

root="${CLAUDE_PROJECT_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
logs="${root}/docs/progress"

printf 'Project record, from docs/progress (process: docs/process.md; gate: bash tools/ci.sh)\n'

open=0
shopt -s nullglob
for log in "${logs}"/[0-9][0-9][0-9]-*.md; do
  status="$(sed -n 's/^\*\*Status:\*\*[[:space:]]*//p' "${log}" | head -n 1)"
  case "${status}" in
    [Rr]eleased*) continue ;;
  esac
  open=$((open + 1))
  title="$(sed -n 's/^# //p' "${log}" | head -n 1)"
  printf '\n%s\n  Log: docs/progress/%s\n  Status: %s\n' \
    "${title:-$(basename "${log}")}" "$(basename "${log}")" "${status:-none recorded}"
  waiting="$(awk '
    /^## Waiting on a decision/ { inside = 1; next }
    /^## / { inside = 0 }
    inside && /^- / { print "    " $0 }
  ' "${log}" | cut -c 1-200 | head -n 8)"
  if [[ -n "${waiting}" ]]; then
    printf '  Waiting on a decision:\n%s\n' "${waiting}"
  fi
done

if [[ "${open}" -eq 0 ]]; then
  printf '\nNo feature is open. Start one with /spec <idea>.\n'
fi
exit 0
