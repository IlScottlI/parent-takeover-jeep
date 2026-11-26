---
description: Report where every feature stands, from the progress logs
argument-hint: [feature number]
---

Report the project's status. Change nothing.

If I gave a feature number ($ARGUMENTS), report only that feature, with its full Steps table. Otherwise:

1. Read every log in docs/progress and the Status line of every spec in docs/features.
2. Run `python3 tools/check_record.py` and `git status --short`.
3. Reply with one table: feature, spec status, current step, steps done out of total, scenarios with a result out
   of total. Then every item under Waiting on a decision, with its recommended answer. Then the record check's
   result and whether the working tree has uncommitted changes.
4. Where a log and its spec disagree, say so and name both lines.
5. End with the one thing I should do next.
