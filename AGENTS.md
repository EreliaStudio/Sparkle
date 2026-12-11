# Erelia Studio — Agent Instructions

Applies to all Erelia Studio C++ projects.

## Required reading

Read the current canonical documents before designing, implementing or reviewing C++ code:

- [CODING_STYLE.md](https://github.com/EreliaStudio/KnowledgeBase/blob/master/CODING_STYLE.md)
- [ARCHITECTURE_STYLE.md](https://github.com/EreliaStudio/KnowledgeBase/blob/master/ARCHITECTURE_STYLE.md)
- [WORKFLOW.md](https://github.com/EreliaStudio/KnowledgeBase/blob/master/WORKFLOW.md)
- [Sparkle Feature Cheat Sheet](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Sparkle/Sparkle%20Feature%20Cheat%20Sheet.md)

Report missing or inaccessible documents. Do not silently use archived rules or treat draft rules as approved. Do not implement C++ changes if the required workflow gate or governing instructions cannot be established.

Use the Sparkle Feature Cheat Sheet as a discovery index. Read only the feature pages relevant to the task, then verify their linked declarations and tests against the dependency revision. Do not load every feature page by default.

For project initiation, functional specification, roadmap preparation or changes to approved product scope, follow [PROJECT_PLANNING.md](https://github.com/EreliaStudio/KnowledgeBase/blob/master/PROJECT_PLANNING.md). Use the approved project documents under `Projects/` as the functional reference for planned work.

## Working rules

- Inspect the existing code and dependency versions. Reuse suitable functionality rather than duplicating it.
- Follow the workflow and stay within the approved functional and architectural contract.
- Review your own design before requesting approval; review the implementation and verify it before delivery.
- Report material deviations, uncertainties and blockers. Do not claim unrun checks passed.
- Synchronize this file to the target repository root unless instructed otherwise; preserve project-specific instructions separately and report conflicts. Do not silently overwrite them.

Communicate with the maintainer in French. Write code, technical documentation, commits, issues and pull requests in English.

The archive is historical, not normative. Explicitly approved task-specific exceptions must be recorded.
