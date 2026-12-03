---
description: Run a phase gate and summarize the result.
argument-hint: [phase-number, optional]
allowed-tools: Bash(ctest *), Bash(cmake *)
---

Run `ctest -L gate_p$ARGUMENTS --output-on-failure` (if no argument is given, use the current phase from CLAUDE.md). Report passed and failed tests. On failure, follow the debugging protocol in Section 0 of docs/PLAN.md: re-run earlier gates, then suggest the first place to look. Do not change code.
