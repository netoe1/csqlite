# csqlite — Agent Instructions

## Project Overview

`csqlite` is a lightweight **mini-ORM and SQL query builder** written in C on top of `libsqlite3`.
Its goal is to provide a safe, ergonomic, and predictable C API for database connections, parameterized query construction, schema definitions, and mapping rows to C structs.

All code, comments, error messages, documentation, and agent rules in this repository must be written in **English**.

## Tech Stack & Build

- **Language**: C11 (`-std=c11`)
- **Compiler**: `gcc` (also keep compatible with `clang`)
- **Flags**: `-Wall -Wextra -Werror -Wpedantic`
- **Dependency**: `libsqlite3` (`-lsqlite3`)
- **Build System**: GNU `Makefile` at the repository root

Standard commands (once the `Makefile` is in place):
- `make` — build the library
- `make test` — build and run the test suite
- `make ASAN=1 test` — run tests with AddressSanitizer and UndefinedBehaviorSanitizer
- `make clean` — remove generated build artifacts

## Directory Layout

- `specs/` — Specific feature and API specifications (Spec-Driven Development)
- `include/csqlite/` — Public headers exposed to consumers (e.g., `csqlite.h`, `error.h`, `connection.h`, `query.h`, `schema.h`, `orm.h`)
- `src/` — Library implementation (`.c`) and private internal headers
- `tests/` — Unit and integration tests
- `examples/` — Small runnable usage examples
- `build/` — Generated object files, libraries, and test binaries (gitignored)
- `.agents/rules/` — Modular coding, SQLite/ORM, and testing rules
- `backup/` — Archived legacy code; **do not modify, include, or build files from `backup/`**

## Architecture Principles

Keep concerns cleanly separated across layers:
1. **Connection / Session**: Lifecycle of `sqlite3*`, transactions, and error state.
2. **Query Builder**: Composable, parameterized SQL construction (`SELECT`, `INSERT`, `UPDATE`, `DELETE`, `WHERE`, `JOIN`, `ORDER BY`, `LIMIT`).
3. **Schema / Metadata**: Declarative table and column descriptors mapping C struct fields to SQLite columns.
4. **Mini-ORM**: High-level CRUD operations built on top of the Query Builder and Schema layers.

## Agent Workflow & Definition of Done

This repository uses **Spec-Driven Development**: every new feature or public API must have a specific, unambiguous specification in `specs/` before implementation begins.

Before finishing any task:
1. Follow all modular rules in `.agents/rules/` (including Spec-Driven Development and commit guidelines).
2. Ensure the implementation and tests strictly match the corresponding spec in `specs/`.
3. Keep diffs focused and minimal; avoid unrelated refactors.
4. Ensure the project compiles cleanly with zero warnings (`-Werror`).
5. Add or update unit tests for any new behavior or bug fix, and verify `make test` passes.
6. Never leave stray `.db` or temporary files in the repository.
