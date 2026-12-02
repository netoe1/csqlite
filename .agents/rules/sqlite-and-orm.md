# SQLite, Query Builder, and Mini-ORM Rules

## SQL Injection Prevention
- The Query Builder **must** separate SQL structure from runtime values.
- Never interpolate user values into SQL strings. Always emit parameter placeholders (`?` or `?N`) and bind values with `sqlite3_bind_*` (`sqlite3_bind_int64`, `sqlite3_bind_double`, `sqlite3_bind_text`, `sqlite3_bind_blob`, `sqlite3_bind_null`).
- Validate or safely quote SQL identifiers (table names, column names, aliases) before embedding them in generated SQL.

## SQLite Resource Lifecycle
- Prefer `sqlite3_prepare_v2` / `sqlite3_step` / `sqlite3_finalize` over `sqlite3_exec` for all parameterized queries and ORM operations.
- Always call `sqlite3_finalize()` on every prepared statement on both success and error paths.
- Always free any SQLite-allocated error string with `sqlite3_free()`.
- Always close `sqlite3*` handles via `sqlite3_close()` (or `sqlite3_close_v2()`) even when `sqlite3_open()` fails and returns a non-NULL handle.
- Enable foreign keys explicitly when required (`PRAGMA foreign_keys = ON;`).

## Query Builder & Mini-ORM Design
- Keep builder objects reusable or cleanly disposable via explicit `_init` / `_destroy` pairs.
- Represent NULLable SQL values explicitly in the ORM layer rather than relying on ambiguous sentinel values.
- Use `offsetof` and explicit field descriptors (name, SQLite type, offset, size, constraints) for mapping C structs to table columns.
- Support explicit transactions (`begin`, `commit`, `rollback`) and ensure failed multi-step ORM operations can roll back cleanly.
