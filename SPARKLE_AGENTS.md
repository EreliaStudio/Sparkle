# Sparkle-specific contributor instructions

The canonical root [AGENTS.md](AGENTS.md) and its referenced current KnowledgeBase documents govern workflow and architecture. The original historical development guide is not normative. The following project-specific rules remain applicable where compatible with the canonical instructions.

## Working rules

- Read the current task or pull request's acceptance criteria and relevant source
  before editing. A specific task contract takes precedence over general style.
- Favor explicit behavior, meaningful single-responsibility objects/traits, and
  smaller cohesive designs rather than unnecessary wrappers or speculative
  generic abstractions.
- Ask the maintainer about significant unresolved architecture decisions rather
  than silently choosing between materially different designs.
- Keep changes inside the agreed scope, preserve existing public contracts unless
  an API change is authorized, and report unrelated improvements separately.
- Add appropriate public-API, failure-path, lifecycle, and concurrency tests.
  Do not claim tests or CI passed unless they were run against the changed head.
- Never introduce `detail`, `details`, or capitalization variants as namespaces.
  Use private class members, anonymous namespaces in source files, or meaningfully
  named domain APIs. Keep reusable expert-level APIs public; do not hide them in
  generic implementation namespaces or rename a prohibited namespace to a synonym.
- Apply the repository's pinned clang-format configuration to changed C++ code.

