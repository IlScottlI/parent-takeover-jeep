---
description: Build an accepted spec one step at a time, keeping its progress log current
argument-hint: <feature number, for example 002>
---

Build feature $ARGUMENTS.

1. Read its spec in docs/features and its log in docs/progress. Read docs/process.md.
2. If the spec's status is still Draft, or it contains a clarification marker, stop and say so: the spec needs the
   review round first (/spec). Build a Draft only if I tell you to proceed on the recommended answers, and then
   record each as an assumed decision.
3. Work on a branch named feature/NNN-<name>. Create it if it does not exist.
4. Run Step 0 first: every design exit criterion, with its result recorded in the spec. If one fails, stop and tell
   me how the design changes.
5. Take the next step of the implementation sequence that is Not started. Follow the delivery loop in
   docs/process.md: narrowest test first, then `bash tools/ci.sh`.
6. At every milestone update the log with the progress-log skill: the step's state and times, the verification
   table, one Log line. Fill the Result column of the spec's verification plan as scenarios are proven. Run
   `python3 tools/check_record.py --write` when a status or a result changes.
7. Commit after each step that passes the gate, and record the hash in the log. Do not push.
8. When a hard stop condition in docs/process.md applies, stop, record it under Waiting on a decision with a
   recommended answer, and tell me.
9. After each step, tell me what now works, how I can see it, and what the next step is. When every step is Done,
   ask the verifier subagent for an independent run, report what it found, and tell me the feature is ready for
   /finish.

Report results as they are. A failing test is reported as failing, with its output.
