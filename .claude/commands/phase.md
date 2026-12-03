---
description: Start a phase. Verifies the previous gate, then writes only the design-note proposal.
argument-hint: [phase-number]
---

Start Phase $ARGUMENTS of Morphogen.

1. Read CLAUDE.md, Sections 0 to 3 of docs/PLAN.md, and Phase $ARGUMENTS only.
2. Run `ctest -L gate_p<previous>` on a clean build and report the result. If it fails, stop and report.
3. Create docs/design/p<NN>-<slug>.md from docs/design/TEMPLATE.md. Fill in Section 1 and all of Section 2 (proposal). Explain every C++ construct by what it does in this code, and name the rejected alternatives.
4. Do not write or change any source code. Stop and wait for my review of the note.
