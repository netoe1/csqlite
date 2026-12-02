# Commit Guidelines

## Message Format

Every commit message must follow this format:

```text
<type> - <short message>
```

### Allowed Types
- `feat` — new feature or capability
- `fix` — bug fix
- `docs` — documentation, comments, or agent instructions/rules
- `refactor` — code restructuring without changing external behavior
- `test` — adding or updating tests
- `build` — Makefile, compiler flags, or dependency changes
- `chore` — maintenance tasks (e.g., archiving legacy files, `.gitignore` updates)

### Rules
- Write all commit messages in **English**.
- Keep `<short message>` concise, imperative, and lowercase (under 72 characters, no trailing period).
- Prefer **one commit per file** (or one tightly focused atomic change) so history stays easy to inspect and revert.

### Examples
- `feat - add connection open and close API`
- `fix - handle NULL pointer in query builder`
- `docs - add AGENTS.md repository instructions`
- `test - add unit tests for SELECT query builder`
- `chore - archive legacy source files into backup directory`
