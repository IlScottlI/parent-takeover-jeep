#!/usr/bin/env bash
# Says whether this machine is ready to work in the repository, and for
# anything missing, the command that fixes it. Changes nothing.
set -uo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
plugin="spec-driven-development"
marketplace="spec-driven-development-skills"
marketplace_repo="IlScottlI/spec-driven-development-skills"
missing=0

ok() { printf 'ok       %s\n' "$1"; }
miss() {
  missing=$((missing + 1))
  printf 'missing  %s\n' "$1"
  shift
  printf '         %s\n' "$@"
}

for tool in git python3 bash; do
  if command -v "${tool}" >/dev/null 2>&1; then
    ok "${tool}"
  else
    miss "${tool}" "Install ${tool} with your system's package manager."
  fi
done

if command -v claude >/dev/null 2>&1; then
  ok "claude ($(claude --version 2>/dev/null | head -n 1))"
  if claude plugin list 2>/dev/null | grep -q "${plugin}@${marketplace}"; then
    ok "plugin ${plugin}"
  else
    miss "plugin ${plugin}" \
      "claude plugin marketplace add ${marketplace_repo}" \
      "claude plugin install ${plugin}@${marketplace}" \
      "The skills repository is private: accept its GitHub invitation and sign git in first (gh auth login)."
  fi
else
  miss "claude" "Install Claude Code: https://code.claude.com/docs"
fi

if [[ -f "${repo_root}/.starter-named" ]]; then
  ok "project named ($(head -n 1 "${repo_root}/.starter-named"))"
else
  miss "project name" "bash tools/new-project.sh \"My Project\" \"One sentence about what it is.\""
fi

if command -v python3 >/dev/null 2>&1; then
  if result="$(python3 "${repo_root}/tools/check_record.py" 2>&1)"; then
    ok "record check"
  else
    miss "record check" "${result##*$'\n'}" "Run python3 tools/check_record.py to see each error."
  fi
fi

if [[ "${missing}" -gt 0 ]]; then
  printf '\n%s missing. Fix the lines above and run this again.\n' "${missing}"
  exit 1
fi
printf '\nReady. Open the folder in Claude Code and type /spec <idea>.\n'
