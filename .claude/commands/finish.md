---
description: Finish a built feature, complete its record and open one pull request
argument-hint: <feature number, for example 002>
---

Finish feature $ARGUMENTS with the feature-finish skill of the spec-driven-development plugin.

1. Confirm the build is done: every step in the log is Done, every acceptance scenario has a result in the spec's
   verification plan, and `bash tools/ci.sh` passes on the final code. If any of these is not true, stop and tell me
   which.
2. Ask the verifier subagent for an independent run. If it could not reproduce a claim, stop and tell me.
3. Finish the record: the spec's status line, decisions and implementation record; the log's status "ready for PR"
   with Waiting on a decision empty; docs/status.md rows for what is now verified; docs/architecture.md for any rule
   this feature proved; CHANGELOG.md. Run `python3 tools/check_record.py --write`.
4. Search what you are about to publish for secrets and for the name of any employer, product, customer, internal
   host or person. The repository is public.
5. Show me the pull request title and description before anything leaves this machine: what it delivers, what it
   does not, the decisions I should know about, how it was verified with counts, and links to the spec and the log.
6. Push the branch and open the pull request only after I say yes. Pushing asks for my confirmation.
7. After I merge, record the merge in the spec and the log. Say the feature is released only when a release exists
   and its assets have been downloaded and checked.
