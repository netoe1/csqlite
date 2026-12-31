# Spec 010: Zero-SQL Mini-ORM CRUD & Struct Mapping

- **Status**: Implemented
- **Module**: `orm`

## 1. Overview & Motivation
This specification defines the final layer of `csqlite`: zero-SQL CRUD operations and bidirectional C struct mapping built strictly on top of the Query Builder (`include/csqlite/query.h`) and Schema (`include/csqlite/schema.h`) layers. It also introduces the single umbrella header `include/csqlite/csqlite.h` so user applications can include one file and work directly with plain C structs without writing raw SQL or touching `<sqlite3.h>`.

## 2. Scope & Non-Goals
### In Scope
- Public header `include/csqlite/orm.h` (zero `<sqlite3.h>` dependency).
- Umbrella header `include/csqlite/csqlite.h` including `error.h`, `connection.h`, `value.h`, `query.h`, `schema.h`, and `orm.h`.
- CRUD operations on both the implicit default connection and explicit handles (`_on` variants):
  - `csqlite_create` / `csqlite_create_on`
  - `csqlite_find_by_id` / `csqlite_find_by_id_on`
  - `csqlite_find_all` / `csqlite_find_all_on`
  - `csqlite_update` / `csqlite_update_on`
  - `csqlite_delete_by_id` / `csqlite_delete_by_id_on`
- Model-bound Query Builder integration:
  - `csqlite_from(const csqlite_model *model)` — returns a `csqlite_query *` bound to `model`, projecting all table-qualified model columns.
  - `csqlite_join` / `csqlite_left_join` — model-aware join shorthands delegating to `csqlite_query_join`.
  - `csqlite_fetch_all` / `csqlite_fetch_all_on` — executes a `csqlite_from` query and maps matching rows directly into a caller-owned C struct array.
- Strict, alignment- and aliasing-safe (`memcpy`) C11 mapping for `CSQLITE_COL_INT` (`int32_t`, `int64_t`), `CSQLITE_COL_REAL` (`float`, `double`), `CSQLITE_COL_TEXT` (fixed NUL-terminated `char[N]`), `CSQLITE_COL_BLOB` (fixed byte array), and explicit `CSQLITE_NULLABLE` `bool` indicators.

### Out of Scope (Non-Goals)
- Non-integer primary keys in `csqlite_find_by_id*` / `csqlite_delete_by_id*` (use `csqlite_from` + `csqlite_where_eq` + `csqlite_fetch_all` or `csqlite_query_delete` instead).
- Automatic eager or lazy loading of nested relation structs across `JOIN`s (joins filter/query rows for the primary model).
- Bulk batch `INSERT`, `UPSERT` (`ON CONFLICT`), or soft-delete helpers.
- Heap-allocated `char *` or dynamic-length `BLOB` fields inside mapped structs.

## 3. Public C11 API
```c
/* Header: include/csqlite/orm.h */
#ifndef CSQLITE_ORM_H
#define CSQLITE_ORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/query.h"
#include "csqlite/schema.h"

csqlite_status csqlite_create(const csqlite_model *model, void *entity);
csqlite_status csqlite_create_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 void *entity);

csqlite_status csqlite_find_by_id(const csqlite_model *model,
                                  int64_t id,
                                  void *out_entity,
                                  bool *out_found);
csqlite_status csqlite_find_by_id_on(csqlite_conn *conn,
                                     const csqlite_model *model,
                                     int64_t id,
                                     void *out_entity,
                                     bool *out_found);

csqlite_status csqlite_find_all(const csqlite_model *model,
                                void *out_array,
                                size_t max_items,
                                size_t *out_count);
csqlite_status csqlite_find_all_on(csqlite_conn *conn,
                                   const csqlite_model *model,
                                   void *out_array,
                                   size_t max_items,
                                   size_t *out_count);

csqlite_status csqlite_update(const csqlite_model *model, const void *entity);
csqlite_status csqlite_update_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 const void *entity);

csqlite_status csqlite_delete_by_id(const csqlite_model *model, int64_t id);
csqlite_status csqlite_delete_by_id_on(csqlite_conn *conn,
                                       const csqlite_model *model,
                                       int64_t id);

csqlite_query *csqlite_from(const csqlite_model *model);

csqlite_status csqlite_join(csqlite_query *q,
                            const csqlite_model *target_model,
                            const char *left_col,
                            const char *right_col);
csqlite_status csqlite_left_join(csqlite_query *q,
                                 const csqlite_model *target_model,
                                 const char *left_col,
                                 const char *right_col);

csqlite_status csqlite_fetch_all(csqlite_query *q,
                                 void *out_array,
                                 size_t max_items,
                                 size_t *out_count);
csqlite_status csqlite_fetch_all_on(csqlite_conn *conn,
                                    csqlite_query *q,
                                    void *out_array,
                                    size_t max_items,
                                    size_t *out_count);

#endif /* CSQLITE_ORM_H */
```

```c
/* Header: include/csqlite/csqlite.h */
#ifndef CSQLITE_CSQLITE_H
#define CSQLITE_CSQLITE_H

#include "csqlite/error.h"
#include "csqlite/connection.h"
#include "csqlite/value.h"
#include "csqlite/query.h"
#include "csqlite/schema.h"
#include "csqlite/orm.h"

#endif /* CSQLITE_CSQLITE_H */
```

## 4. Behavior & Invariants
- **Validation order**:
  - Every public function validates pointer arguments and `csqlite_model_validate(model)` (and initializes `*out_found = false` or `*out_count = 0` when non-`NULL`) **before** checking `csqlite_default_conn()`. Invalid arguments therefore always return `CSQLITE_ERR_INVALID_ARG` even when no default connection is open.
  - Default-connection functions return `CSQLITE_ERR_STATE` when `csqlite_default_conn() == NULL` (after argument/model validation passes).
- **Struct-to-Value reading (`memcpy`, strict-aliasing & alignment safe)**:
  - All reads use `memcpy` from `(const unsigned char *)entity + col->offset` (and `col->null_offset` when present).
  - If `col->null_offset != CSQLITE_NO_OFFSET`: read `bool is_null`; if `is_null == true`, bind `csqlite_null()`.
  - `CSQLITE_COL_INT`: read `int32_t` (when `col->size == sizeof(int32_t)`) or `int64_t` (when `col->size == sizeof(int64_t)`) and return `csqlite_int((int64_t)v)`.
  - `CSQLITE_COL_REAL`: read `float` (when `col->size == sizeof(float)`) or `double` (when `col->size == sizeof(double)`) and return `csqlite_real((double)v)`.
  - `CSQLITE_COL_TEXT`: require a NUL terminator within `col->size` bytes (`memchr(ptr, '\0', col->size) != NULL`); otherwise return `CSQLITE_ERR_INVALID_ARG`. Bind `csqlite_text(ptr)`.
  - `CSQLITE_COL_BLOB`: bind `csqlite_blob(ptr, col->size)`.
- **Row-to-Struct writing (`memcpy`, zero-initialized slots)**:
  - Before populating a target struct slot, clear it with `memset(slot, 0, model->struct_size)`.
  - Require `csqlite_row_col_count(row) == (int)model->column_count`; otherwise return `CSQLITE_ERR_STATE`.
  - When `csqlite_row_is_null(row, col_idx)` is `true`:
    - If `col->null_offset != CSQLITE_NO_OFFSET`, write `is_null = true` (leaving value bytes zeroed).
    - Else if `(col->flags & (CSQLITE_COL_NOT_NULL | CSQLITE_COL_PRIMARY_KEY)) == 0U`, leave the field zeroed.
    - Else return `CSQLITE_ERR_SQL`.
  - When the SQLite column is non-`NULL`:
    - Require the SQLite storage class to match the model type (INTEGER, FLOAT, TEXT, BLOB respectively); return `CSQLITE_ERR_SQL` before coercion if incompatible.
    - If `col->null_offset != CSQLITE_NO_OFFSET`, write `is_null = false`.
    - `CSQLITE_COL_INT`: read `int64_t v = csqlite_row_int(row, col_idx)`. If `col->size == sizeof(int32_t)`, verify `INT32_MIN <= v && v <= INT32_MAX` (else return `CSQLITE_ERR_RANGE`), convert to `int32_t`, and write via `memcpy`. Otherwise write `int64_t` via `memcpy`.
    - `CSQLITE_COL_REAL`: read `double v = csqlite_row_real(row, col_idx)`. Reject values outside [-FLT_MAX, FLT_MAX] with `CSQLITE_ERR_RANGE` before narrowing to float. For a primary key, also return `CSQLITE_ERR_RANGE` if `(double)(float)v != v`. Write `float` (narrowed cast) or `double` via `memcpy` according to `col->size`.
    - `CSQLITE_COL_TEXT`: read `const char *txt = csqlite_row_text(row, col_idx)`. Use the SQLite UTF-8 byte length; if the payload contains a NUL byte or `len >= col->size`, return `CSQLITE_ERR_RANGE`. Copy `len + 1` bytes (including NUL terminator) via `memcpy`.
    - `CSQLITE_COL_BLOB`: read `const void *data = csqlite_row_blob(row, col_idx, &blob_len)`. If `blob_len > col->size` or a primary key has `blob_len != col->size`, return `CSQLITE_ERR_RANGE`. If `blob_len > 0U`, copy `blob_len` bytes via `memcpy` (remaining trailing bytes remain zeroed).
- **`csqlite_create_on(conn, model, entity)` & `csqlite_create(model, entity)`**:
  - Build a parameterized `INSERT` via `csqlite_query_insert(model->table_name)`.
  - If the PK column has `CSQLITE_COL_AUTOINCREMENT`:
    - Omit the PK column from `INSERT` when `model->column_count > 1U`, or bind `csqlite_null()` for the PK column when `model->column_count == 1U`.
    - Bind every non-PK column in model order using `csqlite_query_set()`.
    - Execute via `csqlite_query_exec_on(conn, q)`.
    - On `CSQLITE_OK`, require one directly inserted row; zero rows return `CSQLITE_ERR_NOT_FOUND` without modifying the entity. Then read `int64_t new_id = csqlite_last_insert_rowid(conn)` and write it into `entity` at `pk->offset` via `memcpy` (Spec 008 guarantees `AUTOINCREMENT` PKs are `int64_t`).
  - If the PK column does **not** have `CSQLITE_COL_AUTOINCREMENT`:
    - Bind all columns (including the caller-supplied PK) in model order via `csqlite_query_set()`.
    - Execute via `csqlite_query_exec_on(conn, q)` and do not overwrite `entity`. Zero directly inserted rows return `CSQLITE_ERR_NOT_FOUND`.
- **`csqlite_find_by_id_on(conn, model, id, out_entity, out_found)` & `csqlite_find_by_id(...)`**:
  - Leave the entity untouched for invalid models. Otherwise zero the supplied entity. In both cases set `*out_found = false` if non-`NULL`.
  - Validate `conn`, `model`, `out_entity`, `out_found`.
  - Require `pk->type == CSQLITE_COL_INT` (`CSQLITE_ERR_INVALID_ARG` otherwise).
  - If `pk->size == sizeof(int32_t)`, require `INT32_MIN <= id && id <= INT32_MAX` (`CSQLITE_ERR_RANGE` otherwise).
  - Build `csqlite_from(model)` + `csqlite_where_eq(q, pk->name, csqlite_int(id))` + `csqlite_limit(q, 1)`.
  - Execute via `csqlite_fetch_all_on(conn, q, out_entity, 1U, &count)`.
  - On `CSQLITE_OK`, set `*out_found = (count == 1U)` and return `CSQLITE_OK` (a missing ID is not an error).
- **`csqlite_find_all_on(conn, model, out_array, max_items, out_count)` & `csqlite_find_all(...)`**:
  - Validate `conn`, `model`, `out_count`, and `out_array` (only required when `max_items > 0U`).
  - Build `csqlite_from(model)` + `csqlite_order_by(q, pk->name, CSQLITE_ASC)`.
  - Delegate to `csqlite_fetch_all_on(conn, q, out_array, max_items, out_count)`.
- **`csqlite_update_on(conn, model, entity)` & `csqlite_update(model, entity)`**:
  - Require `model->column_count >= 2U` (at least one non-PK column; otherwise return `CSQLITE_ERR_INVALID_ARG`).
  - Build `csqlite_query_update(model->table_name)`.
  - Add `csqlite_query_set()` for every non-PK column in model order.
  - Add `csqlite_where_eq(q, pk->name, pk_val)` using the entity's PK value.
  - Execute via `csqlite_query_exec_on(conn, q)`.
  - On `CSQLITE_OK`, if `csqlite_changes(conn) == 0`, return `CSQLITE_ERR_NOT_FOUND`; otherwise return `CSQLITE_OK`.
- **`csqlite_delete_by_id_on(conn, model, id)` & `csqlite_delete_by_id(model, id)`**:
  - Require `pk->type == CSQLITE_COL_INT` (`CSQLITE_ERR_INVALID_ARG` otherwise).
  - If `pk->size == sizeof(int32_t)`, require `INT32_MIN <= id && id <= INT32_MAX` (`CSQLITE_ERR_RANGE` otherwise).
  - Build `csqlite_query_delete(model->table_name)` + `csqlite_where_eq(q, pk->name, csqlite_int(id))`.
  - Execute via `csqlite_query_exec_on(conn, q)`.
  - On `CSQLITE_OK`, if `csqlite_changes(conn) == 0`, return `CSQLITE_ERR_NOT_FOUND`; otherwise return `CSQLITE_OK`.
- **`csqlite_from(model)`**:
  - Validates `model` via `csqlite_model_validate(model)`; returns `NULL` if invalid or on allocation failure.
  - Allocates a `SELECT` `csqlite_query` targeting `model->table_name` and stores `const csqlite_model *model` on the internal `struct csqlite_query`.
  - Projects every model column in order as table-qualified identifiers (`"<table>"."<col_i>"`) so joined queries stay unambiguous while remaining fully compatible with `csqlite_where_*`, `csqlite_order_by`, `csqlite_limit`, `csqlite_offset`, `csqlite_count*`, and `csqlite_query_free`.
- **`csqlite_join(q, target_model, left_col, right_col)` & `csqlite_left_join(...)`**:
  - Return `CSQLITE_ERR_INVALID_ARG` if `q == NULL`; return `q->status` if `q` already latched an error.
  - Validate `target_model` via `csqlite_model_validate(target_model)`; on failure, latch and return `CSQLITE_ERR_INVALID_ARG` on `q`.
  - Delegate to `csqlite_query_join(q, CSQLITE_JOIN_INNER /* or CSQLITE_JOIN_LEFT */, target_model->table_name, left_col, right_col)`.
- **`csqlite_fetch_all_on(conn, q, out_array, max_items, out_count)` & `csqlite_fetch_all(...)`**:
  - Set `*out_count = 0` whenever `out_count != NULL`.
  - Return `CSQLITE_ERR_INVALID_ARG` if `conn == NULL` (in `_on`), `q == NULL`, `out_count == NULL`, or `(max_items > 0U && out_array == NULL)`.
  - Return `q->status` if `q` has a latched error.
  - Require `q->kind == CSQLITE_QUERY_SELECT && q->model != NULL`; otherwise return `CSQLITE_ERR_STATE` (raw `csqlite_query_select()` queries and write queries are rejected).
  - If `max_items == 0U`, return `CSQLITE_OK` with `*out_count = 0` without executing SQL (after validating `conn` / default connection and `q`).
  - Execute via `csqlite_query_each_on(conn, q, ...)`, writing up to `max_items` rows into contiguous `struct_size`-strided slots of `out_array`.
  - Stop iteration immediately once `max_items` slots are filled, without stepping another row, and return `CSQLITE_OK` with `*out_count = max_items`.
  - On any execution or mapping error, reset `*out_count = 0` and return that error status.

## 5. Memory & Resource Ownership
- `entity`, `out_entity`, and `out_array` are caller-owned (stack or heap); the ORM never allocates, frees, or retains pointers to them after returning.
- `csqlite_from(model)` returns a heap-allocated `csqlite_query *` owned by the caller, released with `csqlite_query_free()`. `model` must outlive `q` (typically `static const` via `CSQLITE_MODEL`).
- Internal temporary `csqlite_query` objects created by `create`, `find_by_id`, `find_all`, `update`, and `delete_by_id` are always freed via `csqlite_query_free()` on every success and error path.
- No heap-allocated strings or blobs are placed inside mapped structs; all `TEXT` and `BLOB` data is copied inline into the caller's fixed-size struct fields.

## 6. Error Handling
| Condition | Return Code / Value | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `csqlite_from()` with invalid `model` or OOM | `NULL` | All partial allocations freed |
| `NULL` required arg, invalid `model`, non-`INT` PK on `find_by_id*`/`delete_by_id*`, `update*` with `< 2` columns, `max_items > 0` with `out_array == NULL`, or unterminated `TEXT` field | `CSQLITE_ERR_INVALID_ARG` | `*out_found = false`, `*out_count = 0`, `out_entity` zeroed only for valid models and non-`NULL` output; temp query freed; `csqlite_join*` latches error on `q` |
| No active default connection, raw `csqlite_query_select` or write query in `csqlite_fetch_all*`, or row column count mismatch vs `model->column_count` | `CSQLITE_ERR_STATE` | `*out_count = 0`; temp query freed |
| `create*`, `update*` or `delete_by_id*` affects `0` rows | `CSQLITE_ERR_NOT_FOUND` | Temp query freed |
| `UNIQUE`, `NOT NULL`, `FOREIGN KEY`, or `CHECK` violation | `CSQLITE_ERR_CONSTRAINT` | Temp query freed; `entity` PK unchanged on `create*` |
| `id` or SQL `INT` overflows `int32_t`, float overflow, lossy float primary key, short BLOB primary key, NaN parameter, embedded NUL, `TEXT` length `>= col->size`, or `BLOB` length `> col->size` | `CSQLITE_ERR_RANGE` | `*out_count = 0`; temp query freed |
| Heap allocation failure creating internal query or preparing statement | `CSQLITE_ERR_NOMEM` | `*out_count = 0`; all partial allocations freed |
| Unexpected `NULL` in a `PRIMARY KEY` / `NOT NULL` column, incompatible SQLite storage class, or other SQLite error | `CSQLITE_ERR_SQL` | `*out_count = 0`; temp query freed |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject short and empty BLOB keys and rounded float keys with RANGE and zero count. Full BLOB, exact float and double keys update only the selected row.
- [x] Ignored INSERT leaves entity unchanged; capped fetch never steps another row; reject mismatched storage classes and NaN.
- [x] Reject embedded NUL and both signs of float overflow. Both find-by-ID variants preserve output storage for invalid models.
- [x] **Full CRUD lifecycle via umbrella header**: Using `#include "csqlite/csqlite.h"` on the default connection (`csqlite_connect(":memory:")` + `csqlite_sync`), verify `csqlite_create` populates generated `id`, `csqlite_find_by_id` reads back the exact struct, `csqlite_update` persists changes, `csqlite_find_all` returns rows ordered by PK ascending, and `csqlite_delete_by_id` removes the row.
- [x] **All column types, manual PK, and nullable round-trip**: Verify `int32_t`, `int64_t`, `float`, `double`, fixed `char[N]`, fixed `BLOB`, manual non-`AUTOINCREMENT` PK insert (PK preserved), and `CSQLITE_NULLABLE` fields round-tripping `NULL` -> non-`NULL` -> `NULL` across `create`, `find_by_id`, and `update`.
- [x] **Model-bound Query Builder & joins**: Verify `csqlite_from`, `csqlite_where_*`, `csqlite_join`, `csqlite_left_join`, `csqlite_order_by`, `csqlite_limit`, `csqlite_offset`, `csqlite_count`, and `csqlite_fetch_all` (including `max_items` capping when more rows match and `max_items == 0` with `out_array == NULL`).
- [x] **Transactions & multi-DB `_on` handles**: Verify `csqlite_transaction` commits valid ORM writes and rolls back partial writes when callback returns an error, and verify `_on` CRUD operations against an independent explicit `csqlite_conn`.
- [x] **Missing records & constraint violations**: Verify `find_by_id` miss returns `CSQLITE_OK` with `*out_found == false` (zeroed `out_entity`), `update`/`delete_by_id` miss returns `CSQLITE_ERR_NOT_FOUND`, and `UNIQUE`/`NOT NULL`/`FOREIGN KEY` violations return `CSQLITE_ERR_CONSTRAINT` without overwriting `entity`'s PK.
- [x] **Range, bounds, and state error paths**: Verify `TEXT` overflow (`strlen >= col->size`), `BLOB` overflow (`blob_len > col->size`), and `int64_t` -> `int32_t` overflow return `CSQLITE_ERR_RANGE`; unterminated `char[N]` returns `CSQLITE_ERR_INVALID_ARG`; raw `csqlite_query_select` and column-count mismatch in `csqlite_fetch_all` return `CSQLITE_ERR_STATE`; disconnected calls and invalid args return expected errors (`CSQLITE_ERR_STATE` / `CSQLITE_ERR_INVALID_ARG`).
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`, `stmt`, `query_select`, `query_write`, `schema`, `schema_ddl`) and new (`orm`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
