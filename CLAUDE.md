@AGENTS.md

## Claude Code

- Commands: `/spec <idea>`, `/build <NNN>`, `/status`, `/finish <NNN>`. Each is a file in `.claude/commands/`.
- Subagents: `spec-reviewer` and `verifier` review and change nothing. Use them for an independent second look.
- The session starts with the project's status, printed by `.claude/hooks/session-status.sh`. Treat it as the
  starting point and read the logs it names.
- If the feature-spec, progress-log, feature-finish or docs-authoring skill is missing from the session, say so and
  ask the owner to run `bash tools/doctor.sh`. Do not work from memory of what the skill says.
