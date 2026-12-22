# `csqlite` Usage Examples

This directory contains **runnable examples of the complete `csqlite` API** — designed so C developers write **zero raw SQL**, think minimally about connection boilerplate, and work directly with plain C structs.

## Examples Index

1. [`01_quickstart_orm.c`](01_quickstart_orm.c) — Define a C struct, declare a `CSQLITE_MODEL`, connect with `csqlite_connect()`, sync the table automatically with `csqlite_sync()`, and run full CRUD (`create`, `find_by_id`, `update`, `delete_by_id`) without writing any SQL.
2. [`02_query_builder.c`](02_query_builder.c) — Compose type-safe, SQL-injection-proof queries (`where`, `and_where`, `like`, `join`, `order_by`, `limit`, `offset`, `fetch_all`, `count`) using fluent C functions instead of string concatenation.
3. [`03_transactions_and_multi_db.c`](03_transactions_and_multi_db.c) — Use automatic callback transactions (`csqlite_transaction()` — auto-commits on `CSQLITE_OK`, auto-rolls back on error) and optional explicit connection handles (`csqlite_open()` + `_on` functions) when managing multiple databases at once.

## Building & Running

Build all examples from the repository root using the `Makefile`:

```bash
make examples
```

Run the compiled binaries (examples `01` and `03` create gitignored `.db` files in the current directory; `02` runs in `":memory:"`):

```bash
./build/default/examples/01_quickstart_orm
./build/default/examples/02_query_builder
./build/default/examples/03_transactions_and_multi_db
```

To build with AddressSanitizer and UndefinedBehaviorSanitizer enabled:

```bash
make ASAN=1 examples
```

## Implementation Status

All roadmap layers defined via Spec-Driven Development (`specs/001`–`010`) are implemented and covered by automated regression tests:

- **Implemented & Tested (Phases 0–4)**:
  - Unified `csqlite_status` error codes (`include/csqlite/error.h`)
  - Implicit default connection (`csqlite_connect`, `csqlite_disconnect`, `csqlite_default_conn`, `csqlite_error`) and explicit multi-DB handles (`csqlite_open`, `csqlite_close`, `csqlite_last_error`)
  - Automatic callback transactions (`csqlite_transaction`, `csqlite_transaction_on`) and low-level `csqlite_begin` / `csqlite_commit` / `csqlite_rollback`
  - Safe dynamic SQL buffer & identifier escaping (`src/sql_buf.h`)
  - Typed parameters & prepared execution (`include/csqlite/value.h`, `src/stmt.h`)
  - Fluent `SELECT`, `INSERT`, `UPDATE`, and `DELETE` Query Builders (`include/csqlite/query.h`)
  - Declarative `CSQLITE_MODEL` schema descriptors, validation, and `csqlite_sync()` / `csqlite_drop_table()` DDL (`include/csqlite/schema.h`)
  - High-level Mini-ORM CRUD & struct mapping (`include/csqlite/orm.h`, umbrella `include/csqlite/csqlite.h`)
