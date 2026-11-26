---
description: Write the spec for an idea before any code, then run the review round with me
argument-hint: <feature idea or name>
---

Write a feature specification for: $ARGUMENTS

Use the feature-spec skill of the spec-driven-development plugin. If that skill is not available in this session,
stop and tell me to run `bash tools/doctor.sh`.

1. Read docs/process.md, docs/requirements.md, docs/architecture.md and the two most recent specs in docs/features.
   Read the code the feature touches.
2. Size the work with the table in docs/process.md: a full spec from docs/features/_template.md, or a small change
   record from docs/features/_small-change-template.md.
3. Take the next free number in docs/features. Do not implement anything.
4. Fill the Requirements line with the requirements in docs/requirements.md that this feature delivers. If it
   delivers something no requirement covers, add the requirement there first.
5. Put every question the repository cannot answer in Open questions with a recommended answer. Turn each risky
   unknown into a design exit criterion with a pass condition. Write the verification plan and the implementation
   sequence.
6. Create the progress log in docs/progress with the same file name, using the progress-log skill.
7. Run `python3 tools/check_record.py --write` and fix what it reports. Then ask the spec-reviewer subagent to
   review the draft, and fix its blocking findings.
8. Run the review round: show me the spec's path, the one-sentence summary, Scope and Not in scope, and the open
   questions as one numbered list with a recommended answer each. Wait for my answers. Record each as a numbered
   decision, revise the spec, show me what changed, and ask whether it is accepted. Repeat until I accept it.
9. When I accept, set the status line to reviewed and accepted with today's date, run the record check again, and
   tell me which Step 0 experiments come next.
