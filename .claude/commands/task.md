---
description: Implement one task after its design note is confirmed.
argument-hint: [task-id e.g. P5.2]
---

Implement task $ARGUMENTS from docs/PLAN.md.

1. Read the matching design note in docs/design/. If its proposal is not marked confirmed, or Section 3 is empty, stop and ask me.
2. Implement only this task. Add new files to CMake explicitly.
3. Build and run the tests. Report exactly what ran and what it printed. Never loosen a tolerance.
4. Do not commit. Stage the finished files by name with `git add` (never `git add -A`), then print the staged file list and a suggested commit message "$ARGUMENTS: <summary>". I will review `git diff --staged` and commit myself.
5. Fill in Section 4 (As built) of the design note, tick the task in the Section 10 tracker (include these edits in the staged files), and update CLAUDE.md if any fact changed.
