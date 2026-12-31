# Spec 009: Auto-Sync Schema DDL (`csqlite_sync` & `csqlite_drop_table`)

- **Status**: Implemented
- **Module**: `schema`

## 1. Overview & Motivation
With declarative `csqlite_model` descriptors in place, developers should never write raw `CREATE TABLE` or `DROP TABLE` SQL strings manually. This specification defines deterministic DDL generation (`csqlite_schema_create_sql`) and automatic, idempotent table synchronization/removal on both the implicit default connection (`csqlite_sync`, `csqlite_drop_table`) and explicit handles (`csqlite_sync_on`, `csqlite_drop_table_on`).

## 2. Scope & Non-Goals
### In Scope
- Formatting the `CREATE TABLE IF NOT EXISTS ...` DDL for a validated `csqlite_model` (`csqlite_schema_create_sql`).
- Executing `CREATE TABLE IF NOT EXISTS ...` on default or explicit connections (`csqlite_sync`, `csqlite_sync_on`).
- Executing `DROP TABLE IF EXISTS ...` on default or explicit connections (`csqlite_drop_table`, `csqlite_drop_table_on`).
- Column constraints (`PRIMARY KEY`, `AUTOINCREMENT`, `NOT NULL`, `UNIQUE`) and inline `REFERENCES "<fk_table>"("<fk_column>")` foreign key clauses.

### Out of Scope (Non-Goals)
- Schema diffing / `ALTER TABLE` column migrations on pre-existing tables. Existing tables are not retroactively given the new primary-key constraint.
- Multi-column `UNIQUE` constraints or standalone `CREATE INDEX` statements.
- `ON DELETE` / `ON UPDATE` foreign-key actions (may be added in a future spec).

## 3. Public C11 API
```c
/* Extensions to Header: include/csqlite/schema.h */
#include "csqlite/connection.h"

csqlite_status csqlite_schema_create_sql(const csqlite_model *model,
                                         char *buf,
                                         size_t buf_size);

csqlite_status csqlite_sync(const csqlite_model *model);
csqlite_status csqlite_sync_on(csqlite_conn *conn, const csqlite_model *model);

csqlite_status csqlite_drop_table(const csqlite_model *model);
csqlite_status csqlite_drop_table_on(csqlite_conn *conn,
                                     const csqlite_model *model);
```

## 4. Behavior & Invariants
- **Validation**:
  - Every DDL function validates `model` via `csqlite_model_validate(model)` before generating or executing SQL.
  - `csqlite_sync(model)` and `csqlite_drop_table(model)` validate `model` **before** checking `csqlite_default_conn()`, ensuring invalid models always return `CSQLITE_ERR_INVALID_ARG` even when disconnected.
- **Canonical `CREATE TABLE` DDL format**:
  - `CREATE TABLE IF NOT EXISTS "<table>" (<col_0>, <col_1>, ...)`
  - Each column `<col_i>` is formatted in order as:
    `"<name>" <TYPE>[ PRIMARY KEY][ AUTOINCREMENT][ NOT NULL][ UNIQUE][ REFERENCES "<fk_table>"("<fk_column>")]`
  - Every primary key emits `NOT NULL` even when the flag is omitted; integer rowid allocation still accepts NULL on INSERT.
  - All identifiers (`table`, `name`, `fk_table`, `fk_column`) are validated and double-quoted using `csqlite_sql_buf_append_ident()`.
- **`csqlite_schema_create_sql(model, buf, buf_size)`**:
  - Initializes `buf[0] = '\0'` whenever `buf != NULL && buf_size > 0`.
  - Returns `CSQLITE_ERR_INVALID_ARG` if `buf == NULL`, `buf_size == 0`, or `csqlite_model_validate(model)` fails.
  - Returns `CSQLITE_ERR_RANGE` (leaving `buf[0] = '\0'`) if the generated DDL plus NUL terminator exceeds `buf_size`.
  - Copies the complete NUL-terminated DDL into `buf` and returns `CSQLITE_OK`.
- **`csqlite_sync_on(conn, model)` & `csqlite_sync(model)`**:
  - Executes the generated `CREATE TABLE IF NOT EXISTS ...` statement via `csqlite_stmt_exec(conn, ddl, NULL)`.
  - Idempotent: calling repeatedly on an existing table succeeds with `CSQLITE_OK`.
- **`csqlite_drop_table_on(conn, model)` & `csqlite_drop_table(model)`**:
  - Formats `DROP TABLE IF EXISTS "<table>"` and executes it via `csqlite_stmt_exec(conn, sql, NULL)`.
  - Idempotent: dropping an already absent table succeeds with `CSQLITE_OK`.

## 5. Memory & Resource Ownership
- Temporary `csqlite_sql_buf` buffers used internally during DDL construction are always destroyed before returning.
- `buf` in `csqlite_schema_create_sql()` is caller-owned; `csqlite` writes at most `buf_size` bytes and never retains a pointer to `buf`.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `conn == NULL`, `model == NULL`, invalid `model`, or `buf == NULL`/`buf_size == 0` | `CSQLITE_ERR_INVALID_ARG` | `buf[0] = '\0'` when `buf != NULL && buf_size > 0`; no SQL executed |
| `buf_size` smaller than DDL length + 1 | `CSQLITE_ERR_RANGE` | `buf[0] = '\0'`; internal DDL buffer freed |
| `csqlite_sync()` or `csqlite_drop_table()` with no active default connection | `CSQLITE_ERR_STATE` | No SQL executed |
| Allocation failure constructing DDL | `CSQLITE_ERR_NOMEM` | Internal buffers freed |
| SQLite error executing DDL (e.g., dropping parent referenced by FK rows) | Mapped `csqlite_status` | Internal buffers freed; statement finalized |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Non-integer primary keys reject NULL; integer auto-IDs continue to work.
- [x] **DDL SQL generation**: Verify exact `CREATE TABLE IF NOT EXISTS ...` output for `User` (PK+AUTOINCREMENT, `NOT NULL`, `UNIQUE`, `INT`, `REAL`, nullable `TEXT`) and `Post` (`REFERENCES "users"("id")`), plus `CSQLITE_ERR_RANGE` when buffer is too small and `CSQLITE_ERR_INVALID_ARG` for `NULL`/zero buffer or invalid model.
- [x] **Idempotent sync & constraint enforcement**: Call `csqlite_sync_on()` twice on `:memory:` and verify `NOT NULL`, `UNIQUE`, and `FOREIGN KEY` constraints are enforced by SQLite via `csqlite_query_insert` + `csqlite_query_exec_on`.
- [x] **Drop table & re-sync**: Sync a table, insert a row, drop via `csqlite_drop_table_on()`, verify dropping again returns `CSQLITE_OK`, verify querying the dropped table fails (`CSQLITE_ERR_SQL`), and verify re-syncing recreates a clean empty table.
- [x] **Default connection sync & drop**: Connect via `csqlite_connect(":memory:")`, call `csqlite_sync(&Model)`, insert and count a row via Query Builder, drop via `csqlite_drop_table(&Model)`, and disconnect cleanly.
- [x] **DDL error paths**: Verify disconnected `csqlite_sync` / `csqlite_drop_table` (`CSQLITE_ERR_STATE`), invalid model when disconnected (`CSQLITE_ERR_INVALID_ARG`), and `NULL` conn / `NULL` model in `_on` variants (`CSQLITE_ERR_INVALID_ARG`).
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`, `stmt`, `query_select`, `query_write`, `schema`) and new (`schema_ddl`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
