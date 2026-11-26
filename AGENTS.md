# Power Wheels Parent Takeover

Drive-by-wire for a Power Wheels Jeep Wrangler 4xe: an ESP32-S3 vehicle controller steers with a servo and drives
through a RoboClaw, and a parent with an Xbox controller can take over. It is an experimental prototype, not
safety-certified. The system is specified in [docs/system/](docs/system/README.md). Everything under `docs/` is the
record, not runtime.

Read [docs/process.md](docs/process.md) before starting any work, and
[docs/architecture.md](docs/architecture.md) before changing code. When a feature teaches you a rule about this
codebase, add it to the architecture page, naming the feature that proved it.

## Don't

- Never reset, amend, force-push or delete a branch by force. A hook blocks these; make a new commit instead
  ([R5](docs/requirements.md#r5---history-is-not-rewritten)).
- Never overwrite or revert a change you did not make. Ask.
- Never invent an external interface, schema or service. Confirm it from its source or stop and report
  ([hard stop conditions](docs/process.md#hard-stop-conditions)).
- Never put a secret (WiFi or Bluetooth credentials, keys), a work-related name, an internal host or a family
  member's name in any file ([boundaries](docs/architecture.md#boundaries)).
- Never push or open a pull request without the owner's yes.
- Never flash any board or command any actuator except under a test procedure the owner has reviewed for that
  firmware revision ([R8](docs/requirements.md#r8---reviewed-procedures-before-hardware)).
- Never make a fault reaction drive the steering to center, and never permit propulsion during calibration or with a
  sensor fault latched ([fault reactions](docs/system/03-safety.md#fault-reactions)).
- Never add autonomy code to the initial release ([R28](docs/requirements.md#r28---autonomy-is-kept-separate)).

## How a feature is built

- **Spec first.** Write `docs/features/NNN-<name>.md` from [the template](docs/features/_template.md) before any
  code, with the feature-spec skill. Nothing is implemented until the owner accepts the spec and Step 0 is recorded
  ([the four gates](docs/process.md#the-four-gates)).
- **Log while building.** Keep `docs/progress/NNN-<name>.md` current at every step, test run, commit and decision,
  with the progress-log skill ([format](docs/progress/README.md)).
- **One slice at a time.** Narrowest test first, then the gate ([delivery loop](docs/process.md#delivery-loop)).
- **Finish in one pull request** that carries the finished record, with the feature-finish skill.
- **Docs train people and models.** Every page has frontmatter, one audience and no secrets, with the
  docs-authoring skill ([rules](docs/README.md#rules-for-every-page)).
- **Report faithfully.** A failure is recorded as a failure, with its output
  ([evidence](docs/process.md#evidence)).

## Rules of this codebase

- The skills load from the plugin `spec-driven-development`; they are not edited here
  ([boundaries](docs/architecture.md#boundaries)).
- `docs/traceability.md` is generated; never edit it by hand.
- Project build, lint and test commands go inside the `PROJECT GATES` block of `tools/ci.sh`.
- Requirements are numbered once and cited by specs ([requirements](docs/requirements.md)).

## Commands

- Gate: `bash tools/ci.sh` · Record check: `python3 tools/check_record.py` · Regenerate traceability:
  `python3 tools/check_record.py --write`
- Tests of the tools: `python3 -m unittest discover -s test` · Machine check: `bash tools/doctor.sh`
- How to work efficiently: [docs/process.md](docs/process.md#working-efficiently).
