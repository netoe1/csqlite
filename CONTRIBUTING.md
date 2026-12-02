# Contributing to `csqlite`

Thank you for your interest in contributing to **csqlite** — a lightweight C11 mini-ORM and SQL query builder built on top of `libsqlite3`.

All code, specifications, comments, documentation, commit messages, and pull requests must be written in **English**.

## Prerequisites

- **Compiler**: `gcc` or `clang` with C11 support
- **Build tool**: GNU `make`
- **Library**: `libsqlite3` development headers (e.g., `libsqlite3-dev` on Debian/Ubuntu)

## Development Workflow

`csqlite` follows **Spec-Driven Development (SDD)** and **Automated Regression Testing**:

1. **Read the repository context first**: Review `AGENTS.md`, `.agents/rules/`, and existing files under `specs/`, `include/csqlite/`, `src/`, and `tests/`.
2. **Start with a specific spec**: Every new feature or public API change must have a specification in `specs/NNN-<feature-name>.md` following [`specs/TEMPLATE.md`](specs/TEMPLATE.md).
3. **Write automated regression tests**: Every new feature and every bug fix must include automated tests in `tests/` using SQLite in-memory databases (`":memory:"`).
4. **Implement cleanly**: Keep your implementation simple, safe, readable, and efficient. Prefer straightforward code that works reliably over complex abstractions.
5. **Verify the full regression suite**: A change is only ready when **100%** of new and existing tests pass with zero warnings and zero sanitizer errors:
   ```bash
   make clean
   make test
   make ASAN=1 test
   ```

## Coding & Safety Standards

- **Standard & Warnings**: C11 (`-std=c11`), compiling cleanly with `-Wall -Wextra -Werror -Wpedantic`.
- **Naming**: Prefix public symbols with `csqlite_` and public macros/enums with `CSQLITE_`. Keep internal helpers `static`.
- **Memory Safety**: Check all allocations, zero-initialize structs, provide clear ownership and `_destroy`/`_free` cleanup paths, and never use unsafe string functions (`sprintf`, `strcpy`, `strcat`).
- **Error Handling**: Never call `exit()`, `abort()`, `printf()`, or `fprintf()` inside library code. Return explicit `csqlite_status` error codes.
- **SQL Security**: Never interpolate user values into SQL strings. Always use parameterized queries (`?` placeholders with `sqlite3_bind_*`) and finalize every `sqlite3_stmt`.
- **Legacy Code**: Do not modify, include, or compile files inside `backup/`.

## Commit Guidelines

Follow the repository commit message format (see `.agents/rules/commits.md`):

```text
<type> - <short message>
```

Allowed types: `feat`, `fix`, `docs`, `refactor`, `test`, `build`, `chore`.

- Keep `<short message>` concise, imperative, and lowercase (under 72 characters, no trailing period).
- Prefer **one commit per file** (or one tightly focused atomic change).

Examples:
- `feat - add connection open and close API`
- `fix - handle NULL pointer in query builder`
- `test - add regression tests for SELECT builder`

## Pull Request Checklist

Before opening a pull request, confirm that:
- [ ] A specific spec exists in `specs/` following `specs/TEMPLATE.md` (for new features/API changes).
- [ ] Automated regression tests cover happy paths, edge cases, and error paths.
- [ ] `make test` and `make ASAN=1 test` pass with zero warnings and zero leaks.
- [ ] Commits follow `<type> - <short message>`.
- [ ] No stray `.db` or temporary files are committed.

## License & Patent Grant

By contributing to `csqlite`, you agree that your contributions will be licensed under the **GNU General Public License v3.0 (GPL-3.0)** as provided in the [`LICENSE`](LICENSE) file, including the explicit patent license and patent retaliation protections in **Section 11** of the GPL-3.0.
