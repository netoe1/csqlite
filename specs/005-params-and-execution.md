# Spec 005: Parameterized Values & Prepared Execution

- **Status**: Implemented
- **Module**: `query` (parameter & prepared statement layer)

## 1. Overview & Motivation
To prevent SQL injection and avoid manual `sqlite3_prepare_v2` / `sqlite3_bind_*` / `sqlite3_finalize` boilerplate, the Query Builder and Mini-ORM layers require:
1. A lightweight, SQLite-independent public representation of typed SQL values (`csqlite_value`).
2. An internal owned parameter list (`csqlite_param_list`) that safely manages deep copies of `TEXT` and `BLOB` buffers.
3. Prepared statement execution helpers (`csqlite_stmt_exec`, `csqlite_stmt_query`) that reject stacked multi-statement SQL, verify parameter counts, bind values safely, and guarantee `sqlite3_finalize()` on every path.

## 2. Scope & Non-Goals
### In Scope
- Public typed value header `include/csqlite/value.h` (`csqlite_value_type`, `csqlite_value`, and value constructors `csqlite_null`, `csqlite_int`, `csqlite_real`, `csqlite_text`, `csqlite_blob`).
- Internal parameter list (`csqlite_param_list`) with init, destroy, push (deep copy), count, and indexed access.
- Internal prepared execution (`csqlite_stmt_exec`, `csqlite_stmt_query`) with single-statement enforcement, parameter count verification, and callback-based row iteration.

### Out of Scope (Non-Goals)
- Fluent `SELECT`, `INSERT`, `UPDATE`, `DELETE` Query Builders (covered in `specs/006` and `specs/007`).
- Named parameter binding (`:name`, `@name`, `$name`) — positional `?` binding is used.
- Public exposure of `sqlite3_stmt*` (remains internal in `src/stmt.h`).

## 3. Public & Internal C11 API
```c
/* Public Header: include/csqlite/value.h */
#ifndef CSQLITE_VALUE_H
#define CSQLITE_VALUE_H

#include <stddef.h>
#include <stdint.h>

typedef enum csqlite_value_type {
    CSQLITE_VAL_NULL = 0,
    CSQLITE_VAL_INT,
    CSQLITE_VAL_REAL,
    CSQLITE_VAL_TEXT,
    CSQLITE_VAL_BLOB
} csqlite_value_type;

typedef struct csqlite_value {
    csqlite_value_type type;
    union {
        int64_t i64;
        double f64;
        const char *text;
        struct {
            const void *data;
            size_t size;
        } blob;
    } as;
} csqlite_value;

csqlite_value csqlite_null(void);
csqlite_value csqlite_int(int64_t v);
csqlite_value csqlite_real(double v);
csqlite_value csqlite_text(const char *s);
csqlite_value csqlite_blob(const void *data, size_t size);

#endif /* CSQLITE_VALUE_H */
```

```c
/* Internal Header: src/stmt.h */
#ifndef CSQLITE_STMT_H
#define CSQLITE_STMT_H

#include <stddef.h>
#include <sqlite3.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/value.h"

typedef struct csqlite_param_list {
    csqlite_value *items;
    void **owned_bufs;
    size_t count;
    size_t cap;
} csqlite_param_list;

typedef csqlite_status (*csqlite_row_cb)(sqlite3_stmt *stmt, void *ctx);

void csqlite_param_list_init(csqlite_param_list *list);
void csqlite_param_list_destroy(csqlite_param_list *list);
csqlite_status csqlite_param_list_push(csqlite_param_list *list, csqlite_value val);
size_t csqlite_param_list_count(const csqlite_param_list *list);
const csqlite_value *csqlite_param_list_get(const csqlite_param_list *list, size_t index);

csqlite_status csqlite_stmt_exec(csqlite_conn *conn,
                                 const char *sql,
                                 const csqlite_param_list *params);

csqlite_status csqlite_stmt_query(csqlite_conn *conn,
                                  const char *sql,
                                  const csqlite_param_list *params,
                                  csqlite_row_cb on_row,
                                  void *ctx);

#endif /* CSQLITE_STMT_H */
```

## 4. Behavior & Invariants
- **Value constructors**:
  - `csqlite_null()` returns `{ .type = CSQLITE_VAL_NULL }`.
  - `csqlite_int(v)` returns `{ .type = CSQLITE_VAL_INT, .as.i64 = v }`.
  - `csqlite_real(v)` returns `{ .type = CSQLITE_VAL_REAL, .as.f64 = v }`.
  - `csqlite_text(s)` returns `csqlite_null()` if `s == NULL`; otherwise `{ .type = CSQLITE_VAL_TEXT, .as.text = s }`.
  - `csqlite_blob(data, size)` returns `csqlite_null()` if `data == NULL && size == 0`; otherwise `{ .type = CSQLITE_VAL_BLOB, .as.blob = { data, size } }`.
- **Parameter list (`csqlite_param_list`)**:
  - `csqlite_param_list_init(list)` zero-initializes `list`; safe no-op if `list == NULL`.
  - `csqlite_param_list_push(list, val)`:
    - Rejects REAL NaN with `CSQLITE_ERR_RANGE` without modifying the list.
    - Deep-copies `TEXT` (`strlen + 1` bytes) and `BLOB` (`size` bytes when `size > 0`) onto the heap so callers can safely modify or free source buffers immediately after pushing.
    - For zero-length `BLOB` (`data != NULL && size == 0`), stores a non-`NULL` empty sentinel with `owned = NULL` so SQLite binds a zero-length BLOB rather than `NULL`.
    - Grows arrays geometrically (starting at capacity 8) with overflow checks.
  - `csqlite_param_list_count(list)` returns `0` if `list == NULL`.
  - `csqlite_param_list_get(list, index)` returns `NULL` if `list == NULL` or `index >= list->count`.
  - `csqlite_param_list_destroy(list)` frees every owned copy, frees internal arrays, and resets all fields to zero; safe on `NULL` and repeatable.
- **Prepared execution (`csqlite_stmt_exec`, `csqlite_stmt_query`)**:
  - Treats `params == NULL` as `0` parameters.
  - Prepares `sql` via `sqlite3_prepare_v2(conn->db, sql, -1, &stmt, &tail)`.
  - Rejects empty/whitespace-only/comment-only SQL (`stmt == NULL`) with `CSQLITE_ERR_INVALID_ARG`.
  - Rejects stacked multi-statement SQL: after skipping ASCII whitespace, an optional single trailing `;`, and trailing whitespace in `tail`, any remaining non-whitespace byte causes `sqlite3_finalize(stmt)` and `CSQLITE_ERR_INVALID_ARG`.
  - Requires `provided == (size_t)sqlite3_bind_parameter_count(stmt)` (otherwise finalizes and returns `CSQLITE_ERR_INVALID_ARG`).
  - Binds each parameter at 1-based index `(int)(i + 1)` using `sqlite3_bind_null`, `sqlite3_bind_int64`, `sqlite3_bind_double`, `sqlite3_bind_text(..., SQLITE_TRANSIENT)`, or `sqlite3_bind_blob(..., SQLITE_TRANSIENT)`.
  - `csqlite_stmt_exec` steps until `SQLITE_DONE` (ignoring any `SQLITE_ROW`) and always finalizes `stmt`.
  - `csqlite_stmt_query` requires `on_row != NULL`, invokes `on_row(stmt, ctx)` for each `SQLITE_ROW`, aborts early if `on_row` returns non-`CSQLITE_OK` (preserving that status), and always finalizes `stmt`.

## 5. Memory & Resource Ownership
- `csqlite_value` passed to constructors borrows `text`/`blob` pointers; `csqlite_param_list_push()` assumes ownership of heap deep copies stored inside `owned_bufs`.
- On any allocation failure inside `csqlite_param_list_push()`, any temporary copy is freed and the existing `csqlite_param_list` remains intact.
- `sqlite3_stmt*` is never exposed beyond `on_row` and is unconditionally finalized via `sqlite3_finalize()` on both success and failure paths.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `list == NULL`, unknown `val.type`, `TEXT` with `NULL`, `BLOB` with `data == NULL && size > 0` | `CSQLITE_ERR_INVALID_ARG` | List unchanged |
| `TEXT` or `BLOB` byte length `> INT_MAX`, NaN REAL parameter, or capacity overflow | `CSQLITE_ERR_RANGE` | List unchanged |
| Heap allocation failure in `push` | `CSQLITE_ERR_NOMEM` | Temporary copy freed; list unchanged |
| `conn == NULL`, closed handle, `sql == NULL`, empty/whitespace SQL, or `on_row == NULL` | `CSQLITE_ERR_INVALID_ARG` | No SQL executed; `stmt` finalized if prepared |
| Stacked multi-statement SQL in `tail` or parameter count mismatch | `CSQLITE_ERR_INVALID_ARG` | `stmt` finalized; no execution |
| SQLite prepare/bind/step error | Mapped `csqlite_status` (`CSQLITE_ERR_SQL`, `CSQLITE_ERR_CONSTRAINT`, etc.) | `stmt` finalized |
| `on_row` returns non-`CSQLITE_OK` status `st` | `st` | Iteration stops; `stmt` finalized |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject NaN parameters without modifying the list.
- [x] **Value constructors & owned param list**: Verify all 5 constructors, `csqlite_text(NULL)` -> `NULL`, `csqlite_blob(NULL, 0)` -> `NULL`, invalid manually-built values rejected, deep-copy independence when caller mutates stack buffers after `push`, geometric growth (`> 16` items), `NULL`-safety, and double `destroy`.
- [x] **Bind all 5 SQLite types**: Insert a row containing `NULL`, large `INT64`, `REAL`, `TEXT`, and `BLOB` (with embedded `'\0'`), plus a zero-length `BLOB`, then query back and assert exact types and payloads.
- [x] **SQL injection neutrality**: Insert `"' OR '1'='1'; DROP TABLE items; --"` as a bound `TEXT` parameter; verify table remains intact, matching `WHERE name = ?` returns 1 exact row, and non-matching query returns 0 rows.
- [x] **Invalid args & multi-statement rejection**: Verify `NULL` conn, `NULL`/empty/whitespace-only SQL, `NULL` `on_row`, parameter count mismatch (too few / too many), and stacked `"SELECT 1; DROP TABLE items;"` all return `CSQLITE_ERR_INVALID_ARG` and leave `csqlite_close(conn) == CSQLITE_OK`.
- [x] **Constraint errors & cleanup**: Trigger `UNIQUE` violation via `csqlite_stmt_exec`, verify `CSQLITE_ERR_CONSTRAINT`, verify `csqlite_close(conn) == CSQLITE_OK`.
- [x] **Callback early-abort**: Query 3 rows, stop on row 2 returning `CSQLITE_ERR_RANGE`, verify return status is `CSQLITE_ERR_RANGE`, rows visited == 2, and `csqlite_close(conn) == CSQLITE_OK`.
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`) and new (`stmt`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
