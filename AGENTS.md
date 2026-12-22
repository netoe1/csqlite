# csqlite — Agent Instructions

## Project Overview

`csqlite` is a lightweight **mini-ORM and SQL query builder** written in C on top of `libsqlite3`.
Its goal is to provide a safe, ergonomic, and predictable C API for database connections, parameterized query construction, schema definitions, and mapping rows to C structs.

All code, comments, error messages, documentation, and agent rules in this repository must be written in **English**.

## Core Engineering Principles

- **Simple, safe, and efficient first**: Prioritize clean, readable, and maintainable C code that anyone can understand. Prefer a simple, safe, efficient implementation that works over a complex one that is fragile or hard to maintain.
- **Helpful code documentation**: Document public APIs and pertinent implementation details with clear, concise English comments so developers can quickly understand contracts, ownership, and non-obvious behavior.
- **Repository-driven context**: Always read and feed back from the existing repository contents (specs, headers, implementation, tests, and rules) before designing or changing anything.
- **Do not act on doubt**: If requirements, specs, edge cases, or design choices are unclear, **stop and ask the user** instead of guessing or executing changes.

## Tech Stack & Build

- **Language**: C11 (`-std=c11`)
- **Compiler**: `gcc` (also keep compatible with `clang`)
- **Flags**: `-Wall -Wextra -Werror -Wpedantic`
- **Dependency**: `libsqlite3` (`-lsqlite3`)
- **Build System**: GNU `Makefile` at the repository root

Standard commands (once the `Makefile` is in place):
- `make` — build the library
- `make test` — build and run the full automated regression test suite
- `make ASAN=1 test` — run the regression suite with AddressSanitizer and UndefinedBehaviorSanitizer
- `make clean` — remove generated build artifacts

## Directory Layout

- `specs/` — Specific feature and API specifications following `specs/TEMPLATE.md` (Spec-Driven Development)
- `include/csqlite/` — Public headers exposed to consumers (e.g., `csqlite.h`, `error.h`, `connection.h`, `query.h`, `schema.h`, `orm.h`)
- `src/` — Library implementation (`.c`) and private internal headers
- `tests/` — Automated unit and regression test suite
- `docs/examples/` — Target high-level API usage examples (zero raw SQL)
- `build/` — Generated object files, libraries, and test binaries (gitignored)
- `.agents/rules/` — Modular coding, SQLite/ORM, SDD, commit, versioning/tagging, and testing rules
- `backup/` — Archived legacy code; **do not modify, include, or build files from `backup/`**

## Architecture Principles

Keep concerns cleanly separated across layers:
1. **Connection / Session**: Lifecycle of `sqlite3*`, transactions, and error state.
2. **Query Builder**: Composable, parameterized SQL construction (`SELECT`, `INSERT`, `UPDATE`, `DELETE`, `WHERE`, `JOIN`, `ORDER BY`, `LIMIT`).
3. **Schema / Metadata**: Declarative table and column descriptors mapping C struct fields to SQLite columns.
4. **Mini-ORM**: High-level CRUD operations built on top of the Query Builder and Schema layers.

## Agent Workflow & Definition of Done

This repository uses **Spec-Driven Development** and **Automated Regression Testing**:
- Always inspect existing repository files first and **never execute or implement when in doubt** — ask for clarification.
- Every new feature must first have a specific specification written from `specs/TEMPLATE.md`.
- Every new feature and bug fix must have automated regression tests in `tests/`.
- A feature is only considered complete when the implementation matches the spec and **all** new and existing regression tests pass.

Before finishing any task:
1. Follow all modular rules in `.agents/rules/` (including Spec-Driven Development, regression testing, simplicity/safety, and commit guidelines).
2. Ensure the implementation and tests strictly match the corresponding spec in `specs/`.
3. Keep code simple, readable, and diffs minimal; avoid unrelated refactors.
4. Ensure the project compiles cleanly with zero warnings (`-Werror`).
5. Verify the full automated regression suite passes (`make test` and `make ASAN=1 test`).
6. Never leave stray `.db` or temporary files in the repository.

### Versioning & Git Tags
- Follow **Semantic Versioning** (`vMAJOR.MINOR.PATCH`, with `-alpha.N`, `-beta.N`, or `-rc.N` suffixes for pre-releases).
- Always use **annotated tags** (`git tag -a <tag> -m "<English summary>"`) on a clean, pushed commit where `make test` and `make ASAN=1 test` pass.
- Push tags explicitly with `git push origin <tag>` (plain `git push` does not upload tags), and only create/push tags when explicitly requested by the user.
- See `.agents/rules/versioning-and-tags.md` for the full checklist and GitHub Release notes.
