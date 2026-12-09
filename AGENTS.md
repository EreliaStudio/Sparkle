# Instructions for AI contributors to Sparkle

Internal design notes, development guidance and historical reviews are maintained in the private
[Erelia Studio KnowledgeBase](https://github.com/EreliaStudio/KnowledgeBase/tree/master/Sparkle).
Authorized contributors should consult the relevant notes and the original
[AI development guide](https://github.com/EreliaStudio/KnowledgeBase/blob/master/Sparkle/Legacy%20Documentation/docs/ai-development-guidelines.md).
The current code, tests and accepted task requirements are authoritative; historical notes may be outdated.
If the private repository is unavailable, follow the local rules below and report that limitation.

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

