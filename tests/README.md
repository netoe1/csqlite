# `tests/`

Automated unit and regression test suite for `csqlite`. All tests execute against isolated in-memory SQLite databases (`":memory:"`) so running the suite never leaves `.db` files on disk.

> **Important:** The root [`../Makefile`](../Makefile) compiles every `*.c` file in `tests/` (`$(wildcard tests/*.c)`) into `test_runner`. Do **not** place extra scratch files containing `main()` inside `tests/`.

## Running the Tests

```bash
# Default build (-O2)
make test

# AddressSanitizer + UndefinedBehaviorSanitizer build
make ASAN=1 test
```

Both commands compile with `-std=c11 -Wall -Wextra -Werror -Wpedantic`, log each suite/test with `console-logger` (`include/console-logger/`), and exit non-zero on any failure (currently **59 run, 59 passed, 0 failed**).

## Test Files

| File | Suite | Spec Covered |
| :--- | :--- | :--- |
| [`test_main.c`](test_main.c) | Runner entry point | Registers all 10 suites and prints the summary. |
| [`test_harness.h`](test_harness.h) | Test macros | `TEST_SUITE_BEGIN`, `TEST_RUN`, `TEST_ASSERT*` macros backed by `console-logger`. |
| [`test_error.c`](test_error.c) | `error` | [Spec 001](../specs/001-error-handling.md) — status enum & `csqlite_status_str()`. |
| [`test_connection.c`](test_connection.c) | `connection` | [Spec 002](../specs/002-connection.md) — default & explicit connections, foreign keys, errors. |
| [`test_transactions.c`](test_transactions.c) | `transactions` | [Spec 003](../specs/003-transactions.md) — explicit and automatic callback transactions. |
| [`test_sql_buf.c`](test_sql_buf.c) | `sql_buf` | [Spec 004](../specs/004-sql-buffer-and-identifiers.md) — buffer growth, identifier validation, SQL injection blocking. |
| [`test_stmt.c`](test_stmt.c) | `stmt` | [Spec 005](../specs/005-params-and-execution.md) — typed parameter binding & prepared execution. |
| [`test_query_select.c`](test_query_select.c) | `query_select` | [Spec 006](../specs/006-query-select.md) — fluent `SELECT`, `JOIN`, `WHERE`, `ORDER BY`, `LIMIT`/`OFFSET`, `COUNT(*)`. |
| [`test_query_write.c`](test_query_write.c) | `query_write` | [Spec 007](../specs/007-query-write.md) — `INSERT`, `UPDATE`, `DELETE`, unfiltered write guard, constraints. |
| [`test_schema.c`](test_schema.c) | `schema` | [Spec 008](../specs/008-schema.md) — `CSQLITE_MODEL` descriptors & invariant validation. |
| [`test_schema_ddl.c`](test_schema_ddl.c) | `schema_ddl` | [Spec 009](../specs/009-schema-ddl.md) — DDL generation, idempotent `csqlite_sync*`, `csqlite_drop_table*`. |
| [`test_orm.c`](test_orm.c) | `orm` | [Spec 010](../specs/010-orm-crud.md) — umbrella `csqlite.h`, CRUD lifecycle, all types, nullable, joins, transactions, bounds/error paths. |

## Adding a New Regression Suite
1. Create `tests/test_<module>.c` implementing `void register_<module>_tests(csqlite_test_state *state);`.
2. Declare and call `register_<module>_tests(&state);` inside [`test_main.c`](test_main.c).
3. Run `make test` and `make ASAN=1 test`.
