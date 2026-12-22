# `.agents/`

Modular engineering and AI-agent rules for working in `csqlite`. These complement the top-level repository guidelines in [`../AGENTS.md`](../AGENTS.md).

## Rules Index (`rules/`)

| Rule File | Scope |
| :--- | :--- |
| [`rules/spec-driven-development.md`](rules/spec-driven-development.md) | Mandatory Spec-Driven Development workflow and specificity requirements using [`../specs/TEMPLATE.md`](../specs/TEMPLATE.md). |
| [`rules/build-and-testing.md`](rules/build-and-testing.md) | `Makefile` standards, `-Wall -Wextra -Werror -Wpedantic`, automated regression test requirements, and `ASAN=1` verification. |
| [`rules/c-style-and-safety.md`](rules/c-style-and-safety.md) | C11 simplicity/readability principles, English code comments, `csqlite_` / `CSQLITE_` naming, memory ownership, and safe error handling. |
| [`rules/sqlite-and-orm.md`](rules/sqlite-and-orm.md) | SQL injection prevention, prepared statement lifecycle, foreign key enforcement, explicit nullability, and `offsetof`-based struct mapping. |
| [`rules/commits.md`](rules/commits.md) | Atomic commit-per-file convention using `<type> - <short message>`. |
| [`rules/versioning-and-tags.md`](rules/versioning-and-tags.md) | Semantic Versioning, annotated Git tags (`git tag -a`), pre-release conventions, and tagging checklist. |

*(This index intentionally lives in `.agents/` rather than `.agents/rules/` so rule loaders only ingest actionable rule files.)*
