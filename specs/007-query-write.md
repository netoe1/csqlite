# Spec 007: `INSERT`, `UPDATE`, and `DELETE` Query Builders

- **Status**: Implemented
- **Module**: `query`

## 1. Overview & Motivation
To complete the zero-SQL Query Builder layer, applications must be able to construct and execute parameterized `INSERT`, `UPDATE`, and `DELETE` statements without writing raw SQL strings or risking accidental full-table updates/deletes when a `WHERE` clause is omitted.

## 2. Scope & Non-Goals
### In Scope
- Write query constructors: `csqlite_query_insert`, `csqlite_query_update`, `csqlite_query_delete`.
- Column/value assignments via `csqlite_query_set` (shared by `INSERT` and `UPDATE`).
- Reusing existing `WHERE` clauses (`csqlite_query_where`, `and_where`, `or_where`, and shorthand helpers) on `UPDATE` and `DELETE`.
- Safety guard rejecting unfiltered `UPDATE` / `DELETE` unless explicitly opted into via `csqlite_query_allow_unfiltered()`.
- Execution on default or explicit connections (`csqlite_query_exec`, `csqlite_query_exec_on`).
- Kind-mismatch guards across `SELECT` vs. write builders.

### Out of Scope (Non-Goals)
- `INSERT ... ON CONFLICT` / `UPSERT` or multi-row batch `VALUES (...), (...)`.
- `RETURNING` clauses.
- Declarative struct-to-column ORM helpers (`csqlite_create`, `csqlite_update`, `csqlite_delete_by_id`) — covered in Phase 4 (`specs/010-orm-crud.md`).

## 3. Public C11 API
```c
/* Extensions to Header: include/csqlite/query.h */

csqlite_query *csqlite_query_insert(const char *table);
csqlite_query *csqlite_query_update(const char *table);
csqlite_query *csqlite_query_delete(const char *table);

csqlite_status csqlite_query_set(csqlite_query *q,
                                 const char *column,
                                 csqlite_value val);

csqlite_status csqlite_query_allow_unfiltered(csqlite_query *q);

csqlite_status csqlite_query_exec(csqlite_query *q);
csqlite_status csqlite_query_exec_on(csqlite_conn *conn, csqlite_query *q);
```

## 4. Behavior & Invariants
- **Constructors (`csqlite_query_insert`, `csqlite_query_update`, `csqlite_query_delete`)**:
  - Validate `table` using `csqlite_ident_is_valid()`; return `NULL` on invalid name or OOM.
  - Released via `csqlite_query_free()`.
- **Column assignments (`csqlite_query_set`)**:
  - Allowed only on `INSERT` and `UPDATE` queries (`CSQLITE_ERR_STATE` on `SELECT` or `DELETE`).
  - `column` must be a single unqualified identifier (`csqlite_ident_is_valid(column)`); qualified `"table.col"` names are rejected with `CSQLITE_ERR_INVALID_ARG`.
  - Rejects repeated column assignments (ASCII case-insensitive) with sticky `CSQLITE_ERR_INVALID_ARG` before modifying assignments.
  - Pushes `val` into `set_params` (deep-copied) and appends the column/placeholder (`"col"` + `?` for `INSERT`; `"col" = ?` for `UPDATE`).
- **`WHERE` clauses on write queries**:
  - Allowed on `UPDATE` and `DELETE`; rejected on `INSERT` with `CSQLITE_ERR_STATE`.
  - Values are stored in `where_params` separately from `set_params`. Therefore, calling `csqlite_where_*()` **before** `csqlite_query_set()` on an `UPDATE` query still binds parameters in SQL order (`SET` values first, `WHERE` values second).
- **Unfiltered safety guard**:
  - `UPDATE` and `DELETE` without any `WHERE` predicate reject `csqlite_query_sql()` (returning `NULL`) and `csqlite_query_exec*()` (returning `CSQLITE_ERR_STATE`) unless `csqlite_query_allow_unfiltered(q)` was called.
  - `csqlite_query_allow_unfiltered(q)` is valid only on `UPDATE` and `DELETE` (`CSQLITE_ERR_STATE` on `SELECT` or `INSERT`).
  - Incomplete write queries (`missing SET` on `INSERT`/`UPDATE`, or `missing WHERE` without `allow_unfiltered` on `UPDATE`/`DELETE`) return `CSQLITE_ERR_STATE` / `NULL` **without** poisoning `q->status`, so the caller can still add the missing clause and execute `q`.
- **Canonical SQL formats**:
  - `INSERT`: `INSERT INTO "<table>" ("c1", "c2") VALUES (?, ?)`
  - `UPDATE`: `UPDATE "<table>" SET "c1" = ?, "c2" = ?[ WHERE <predicates>]`
  - `DELETE`: `DELETE FROM "<table>"[ WHERE <predicates>]`
- **Kind guards**:
  - `csqlite_query_column`, `csqlite_query_join`, `csqlite_order_by`, `csqlite_limit`, `csqlite_offset`, `csqlite_query_each*`, and `csqlite_count*` require a `SELECT` query (`CSQLITE_ERR_STATE` otherwise).
  - `csqlite_query_exec` and `csqlite_query_exec_on` require a write query (`CSQLITE_ERR_STATE` on `SELECT`).
- **Parameter count**:
  - `csqlite_query_param_count(q)` returns `set_params.count + where_params.count`.

## 5. Memory & Resource Ownership
- All write queries share the same `csqlite_query_free()` destructor, which releases SQL buffers and both `set_params` and `where_params`.
- During `UPDATE` execution, `csqlite_query_exec_on()` builds a temporary combined parameter list (`set_params` followed by `where_params`) and frees it before returning.

## 6. Error Handling
| Condition | Return Code / Value | Side Effects / Cleanup |
| :--- | :--- | :--- |
| Invalid `table` or OOM in write constructor | `NULL` | Partial memory freed |
| `q == NULL`, `conn == NULL`, invalid/qualified/duplicate `column` in `set`, or invalid `val` | `CSQLITE_ERR_INVALID_ARG` | Latched only on builder mutation errors; invalid execution arguments leave status unchanged |
| Kind mismatch (e.g., `set` on `DELETE`, `where` on `INSERT`, `exec` on `SELECT`, `each` on `INSERT`) | `CSQLITE_ERR_STATE` | Latched on mutator mismatch; unlatched on execution mismatch |
| Empty `INSERT`/`UPDATE` (`0` `set` calls) or unfiltered `UPDATE`/`DELETE` without opt-in | `CSQLITE_ERR_STATE` (`NULL` from `_sql`) | `q->status` stays `CSQLITE_OK` so caller can complete `q` |
| `csqlite_query_exec` when default connection is closed | `CSQLITE_ERR_STATE` | No SQL executed |
| SQLite constraint violation (`UNIQUE`, `NOT NULL`, `FOREIGN KEY`, `CHECK`) | `CSQLITE_ERR_CONSTRAINT` | Statement finalized; temporary combined list freed |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject duplicate INSERT and UPDATE assignments case-insensitively; invalid execution arguments leave a healthy query usable.
- [x] UPDATE and DELETE with an unknown column in IS NOT NULL return `CSQLITE_ERR_SQL` and preserve all rows.
- [x] **SQL generation**: Verify exact SQL and `csqlite_query_param_count()` for `INSERT`, filtered `UPDATE`, unfiltered `UPDATE`, filtered `DELETE`, and unfiltered `DELETE`.
- [x] **INSERT execution & types**: Insert rows with all 5 SQLite types (`NULL`, `INT`, `REAL`, `TEXT`, `BLOB`), verify `csqlite_last_insert_rowid()`, `csqlite_changes()`, and read back via `csqlite_query_select`.
- [x] **UPDATE & parameter ordering**: Insert 3 rows, run `UPDATE` calling `csqlite_where_eq()` before `csqlite_query_set()`, verify `csqlite_changes() == 1` and verify updated values via `SELECT`.
- [x] **DELETE & unfiltered safety guard**: Verify unfiltered `UPDATE` and `DELETE` fail with `CSQLITE_ERR_STATE` leaving rows untouched, verify filtered `DELETE` deletes only matching rows, and verify `csqlite_query_allow_unfiltered()` allows full-table `UPDATE`/`DELETE`.
- [x] **Default connection & constraints**: Connect via `csqlite_connect(":memory:")`, run `INSERT`/`UPDATE`/`DELETE` with `csqlite_query_exec()`, trigger `UNIQUE` violation returning `CSQLITE_ERR_CONSTRAINT`, and disconnect cleanly.
- [x] **SQL injection blocked**: Reject injection/qualified identifiers in constructors and `csqlite_query_set()`, while safely binding injection payloads as literal values.
- [x] **Invalid states & kind guards**: Verify empty `INSERT`/`UPDATE`, `SELECT` passed to `exec`, write queries passed to `each`/`count`, `set` on `SELECT`/`DELETE`, `where` on `INSERT`, `allow_unfiltered` on `SELECT`/`INSERT`, and disconnected `csqlite_query_exec()`.
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`, `stmt`, `query_select`) and new (`query_write`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
