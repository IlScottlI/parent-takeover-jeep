# Changelog

Changes a person using the project would notice, newest first.

## Unreleased

- Ready for public reading: a project README with a safety notice, an updated status page, a generated wiring
  diagram and an updated theory of operation; the bench scripts take the host's user name and path from the machine
  instead of naming one; the license names the owner's GitHub handle; the bridge's end-to-end tests skip without pyserial, and the CI installs it.
- Drive-by-wire on the vehicle: the steering loop, the Xbox controller and propulsion through the RoboClaw, as
  experiment firmware (Features [007](docs/features/007-bench-steering-loop.md) to
  [010](docs/features/010-bench-propulsion-roboclaw.md), none verified yet).
- The starter foundation: agent instructions, commands, subagents, hooks, the record folders, the record check and
  the gate, under the MIT license ([Feature 001](docs/features/001-starter-foundation.md)).
