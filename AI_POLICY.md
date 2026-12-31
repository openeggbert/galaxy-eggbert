# AI policy

**From the end of the migration off CNA on, Galaxy Eggbert is developed by people, without AI.** Only the owner
can change this policy.

> **Not in force yet (the owner's decision of 31 December 2026).** The migration ends when games over the internet
> through a server work again ([what is missing](docs/migration/handover.md)). Until then AI may finish the migration,
> and nothing else. Whoever finishes it deletes this paragraph, and the one like it in `AGENTS.md`.

AI must not be used to create or modify anything in this project for contributions.
This includes source code, tests, build scripts, configuration files,
documentation, examples, HTML, CSS, JavaScript, and other web-related content,
images, artwork, audio, models, and other project assets, commit messages,
pull request descriptions, issue reports.

"AI" in this case means a Large Language Model ("LLM"), such as ChatGPT,
Claude, Copilot, Grok, etc.

AI-generated code is based upon sources of unknown origins and may not be
compatible with the licenses applicable to this project, or may introduce
conflicting license terms if it includes code from other projects.

AI can be used to identify issues with contributions to this project,
explain existing code and documentation and architecture, research technologies
and standards and APIs and external documentation.
But the solutions to contributions in this project must be authored by humans.

AI may provide hints or questions that guide human contributors toward their own
solutions. AI must not provide ready-to-use implementations or project-specific
solutions, including complete function bodies, classes, patches, or replacement
code. Small, self-contained educational code examples are permitted, provided
they are not ready-to-use solutions for the project. The purpose of AI assistance
is to improve human understanding and independent problem-solving, not to replace
human implementation.

We have found that AI will frequently hallucinate issues that are not actually
problems in practice, report incorrect information, and describe problems that
are actually not issues at all. If AI identifies a problem with this codebase,
please make sure you understand what it is saying and have independently
confirmed that the issue exists before submitting a bug report or pull request.

By submitting a pull request to this project, you confirm that you are the
author of your changes, have the necessary rights to contribute them, and
comply with all applicable licensing requirements of this project.

## What this does not concern

Compilers, debuggers, static analysers, tests, formatters, the scripts in `tools/` and the workflows on GitHub are
ordinary tools. Use them. Nobody is asked to prove how they work, and nothing here checks it.

## What came before

Much of this project was written with AI, and that is not hidden: which parts, and how that is known, is in
[docs/provenance/ai-involvement.md](docs/provenance/ai-involvement.md). The last such work was the move from CNA to
the game's own C++23 code in December 2026, ordered by the owner ([docs/migration/](docs/migration/README.md)). That
code, its history, its notes and its notices stay as they are; the policy is not applied backwards.
