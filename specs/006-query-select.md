# Spec 006: Fluent `SELECT` Query Builder

- **Status**: Implemented
- **Module**: `query`

## 1. Overview & Motivation
Application code should never assemble `SELECT` queries by concatenating SQL strings or mixing user values into query text. This specification defines an opaque, composable, SQL-injection-proof `SELECT` query builder (`csqlite_query`) and read-only result row accessor (`csqlite_row`) supporting projections, `JOIN`s, `WHERE`/`AND`/`OR` predicates, `ORDER BY`, `LIMIT`/`OFFSET`, `COUNT(*)`, and both default-connection and explicit-handle execution.

## 2. Scope & Non-Goals
### In Scope
- Opaque `csqlite_query` builder (`csqlite_query_select`, `csqlite_query_free`, `csqlite_query_status`).
- Projection selection (`csqlite_query_column`; defaults to `*` when omitted).
- `INNER JOIN` and `LEFT JOIN` clauses (`csqlite_query_join`).
- Composable predicates (`csqlite_query_where`, `csqlite_query_and_where`, `csqlite_query_or_where`) and fluent shorthand helpers (`csqlite_where_eq`, `neq`, `lt`, `lte`, `gt`, `gte`, `like`, `is_null`, `is_not_null`, `and_where_like`).
- Sorting (`csqlite_order_by`) and pagination (`csqlite_limit`, `csqlite_offset`).
- SQL inspection (`csqlite_query_sql`, `csqlite_query_param_count`).
- Execution on default or explicit connections (`csqlite_query_each`, `csqlite_query_each_on`, `csqlite_count`, `csqlite_count_on`).
- Read-only `csqlite_row` column accessors (`col_count`, `col_name`, `is_null`, `int`, `real`, `text`, `blob`).

### Out of Scope (Non-Goals)
- Write builders (`INSERT`, `UPDATE`, `DELETE`) — covered in `specs/007-query-write.md`.
- Schema-to-struct ORM mapping (`csqlite_from`, `csqlite_fetch_all`) — covered in Phase 4 (`specs/010-orm-crud.md`).
- `GROUP BY`, `HAVING`, subqueries, or `OR` parenthesized grouping.

## 3. Public C11 API
```c
/* Header: include/csqlite/query.h */
#ifndef CSQLITE_QUERY_H
#define CSQLITE_QUERY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/value.h"

typedef struct csqlite_query csqlite_query;
typedef struct csqlite_row csqlite_row;

typedef enum csqlite_op {
    CSQLITE_OP_EQ = 0,
    CSQLITE_OP_NEQ,
    CSQLITE_OP_LT,
    CSQLITE_OP_LTE,
    CSQLITE_OP_GT,
    CSQLITE_OP_GTE,
    CSQLITE_OP_LIKE,
    CSQLITE_OP_IS_NULL,
    CSQLITE_OP_IS_NOT_NULL
} csqlite_op;

typedef enum csqlite_sort_dir {
    CSQLITE_ASC = 0,
    CSQLITE_DESC
} csqlite_sort_dir;

typedef enum csqlite_join_type {
    CSQLITE_JOIN_INNER = 0,
    CSQLITE_JOIN_LEFT
} csqlite_join_type;

typedef csqlite_status (*csqlite_query_row_cb)(const csqlite_row *row, void *ctx);

csqlite_query *csqlite_query_select(const char *table);
void csqlite_query_free(csqlite_query *q);
csqlite_status csqlite_query_status(const csqlite_query *q);

csqlite_status csqlite_query_column(csqlite_query *q, const char *column);
csqlite_status csqlite_query_join(csqlite_query *q,
                                  csqlite_join_type type,
                                  const char *table,
                                  const char *left_col,
                                  const char *right_col);
csqlite_status csqlite_query_where(csqlite_query *q,
                                   const char *column,
                                   csqlite_op op,
                                   csqlite_value val);
csqlite_status csqlite_query_and_where(csqlite_query *q,
                                       const char *column,
                                       csqlite_op op,
                                       csqlite_value val);
csqlite_status csqlite_query_or_where(csqlite_query *q,
                                      const char *column,
                                      csqlite_op op,
                                      csqlite_value val);

csqlite_status csqlite_where_eq(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_neq(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_lt(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_lte(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_gt(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_gte(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_like(csqlite_query *q, const char *column, csqlite_value val);
csqlite_status csqlite_where_is_null(csqlite_query *q, const char *column);
csqlite_status csqlite_where_is_not_null(csqlite_query *q, const char *column);
csqlite_status csqlite_and_where_like(csqlite_query *q, const char *column, csqlite_value val);

csqlite_status csqlite_order_by(csqlite_query *q,
                                const char *column,
                                csqlite_sort_dir dir);
csqlite_status csqlite_limit(csqlite_query *q, int64_t limit);
csqlite_status csqlite_offset(csqlite_query *q, int64_t offset);

const char *csqlite_query_sql(csqlite_query *q);
size_t csqlite_query_param_count(const csqlite_query *q);

csqlite_status csqlite_query_each(csqlite_query *q,
                                  csqlite_query_row_cb on_row,
                                  void *ctx);
csqlite_status csqlite_query_each_on(csqlite_conn *conn,
                                     csqlite_query *q,
                                     csqlite_query_row_cb on_row,
                                     void *ctx);
csqlite_status csqlite_count(csqlite_query *q, int64_t *out_count);
csqlite_status csqlite_count_on(csqlite_conn *conn,
                                csqlite_query *q,
                                int64_t *out_count);

int csqlite_row_col_count(const csqlite_row *row);
const char *csqlite_row_col_name(const csqlite_row *row, int col);
bool csqlite_row_is_null(const csqlite_row *row, int col);
int64_t csqlite_row_int(const csqlite_row *row, int col);
double csqlite_row_real(const csqlite_row *row, int col);
const char *csqlite_row_text(const csqlite_row *row, int col);
const void *csqlite_row_blob(const csqlite_row *row, int col, size_t *out_size);

#endif /* CSQLITE_QUERY_H */
```

## 4. Behavior & Invariants
- **Identifier validation**:
  - Base `table` and joined `table` are validated with `csqlite_ident_is_valid()` and emitted double-quoted (`"table"`).
  - Column arguments (`column`, `left_col`, `right_col`) are validated with `csqlite_sql_buf_append_qualified_ident()`, accepting `"col"` or `"tbl.col"` and rejecting injection attempts.
- **Sticky builder error**:
  - Once any mutator fails, `q->status` latches the first non-`CSQLITE_OK` code; subsequent mutators and execution functions return `q->status` without further mutation.
- **Canonical SQL format**:
  - `SELECT <cols|*> FROM "<table>"[ <joins>][ WHERE <predicates>][ ORDER BY <terms>][ LIMIT <n>][ OFFSET <m>]`
  - When `offset` is set without `limit`, `LIMIT -1 OFFSET <m>` is emitted as required by SQLite.
  - `csqlite_query_sql(q)` caches assembled SQL and rebuilds only after mutations, so repeated calls without mutations are O(1) and keep the returned pointer valid; returns `NULL` if `q == NULL` or `q->status != CSQLITE_OK`.
- **Predicates & parameter binding**:
  - All comparison operators (`=`, `!=`, `<`, `<=`, `>`, `>=`, `LIKE`) emit `?` placeholders and push deep-copied values into the query's `WHERE` parameter list in exact clause order.
  - `CSQLITE_OP_IS_NULL` / `CSQLITE_OP_IS_NOT_NULL` emit `IS NULL` / `IS NOT NULL` and ignore `val` (do not push a parameter).
  - `csqlite_query_where` / `csqlite_query_and_where` join with ` AND ` when predicates already exist; `csqlite_query_or_where` requires an existing predicate (`CSQLITE_ERR_STATE` if none) and joins with ` OR `.
- **Counting (`csqlite_count*`)**:
  - Generates `SELECT COUNT(*) FROM "<table>"[ <joins>][ WHERE <predicates>]` (explicitly omitting `ORDER BY`, `LIMIT`, and `OFFSET`) and writes the total into `*out_count`.
- **Row accessors (`csqlite_row_*`)**:
  - Valid only during `on_row` callback execution.
  - Bounds-check `col >= 0 && col < csqlite_row_col_count(row)`; invalid `row` or out-of-range `col` returns safe defaults (`0`, `0.0`, `NULL`, `true` for `is_null`).
  - For zero-length `SQLITE_BLOB` columns, `csqlite_row_blob` returns a non-`NULL` empty sentinel with `*out_size = 0`; for `SQLITE_NULL`, it returns `NULL` with `*out_size = 0`.

## 5. Memory & Resource Ownership
- `csqlite_query_select()` allocates `csqlite_query` on the heap; the caller owns it and must release it with `csqlite_query_free()`.
- `csqlite_query_free(NULL)` is a safe no-op.
- `csqlite_query_sql()` and `csqlite_row_text()` / `csqlite_row_blob()` / `csqlite_row_col_name()` return borrowed pointers; callers must not free them. Borrowed `csqlite_row` pointers expire when `on_row` returns.

## 6. Error Handling
| Condition | Return Code / Value | Side Effects / Cleanup |
| :--- | :--- | :--- |
| Invalid table or OOM in `csqlite_query_select` | `NULL` | All partial memory freed |
| `q == NULL`, invalid identifier, invalid enum, `on_row == NULL`, or `out_count == NULL` | `CSQLITE_ERR_INVALID_ARG` | Latched only on builder mutation errors; invalid execution arguments leave status unchanged; `*out_count = 0` if non-`NULL` |
| `csqlite_query_or_where` with no prior `WHERE` predicate | `CSQLITE_ERR_STATE` | Latched on `q`; `where_buf` unchanged |
| `column`, `join`, `order_by`, `limit`, `offset`, `each*`, or `count*` called on a non-`SELECT` query | `CSQLITE_ERR_STATE` | Latched on mutators; unlatched on execution |
| Negative `limit` or `offset` (`< 0`) | `CSQLITE_ERR_RANGE` | Latched on `q` |
| `csqlite_query_each` / `csqlite_count` with no default connection | `CSQLITE_ERR_STATE` | `*out_count = 0` if non-`NULL` |
| Allocation failure during builder mutation or SQL assembly | `CSQLITE_ERR_NOMEM` | Latched on `q` |
| Callback returns non-`CSQLITE_OK` error `st` | `st` | Iteration stops; statement finalized |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Invalid execution arguments leave a healthy query usable.
- [x] An unknown quoted projection must fail with `CSQLITE_ERR_SQL`.
- [x] **SQL generation & clauses**: Verify exact SQL strings for `SELECT *`, explicit columns, `WHERE` + `AND` + `OR` + `IS NULL` + `IS NOT NULL`, `INNER JOIN` / `LEFT JOIN`, multi-column `ORDER BY`, `LIMIT` + `OFFSET`, `OFFSET`-only (`LIMIT -1 OFFSET N`), and idempotent repeated `csqlite_query_sql(q)`.
- [x] **Live execution (`filter`, `sort`, `paginate`, `count`)**: Populate `:memory:` `users` table, run `csqlite_where_gte` + `csqlite_and_where_like` + `csqlite_order_by` + `csqlite_limit` + `csqlite_offset`, verify exact rows and verify `csqlite_count_on()` ignores `LIMIT`/`OFFSET`.
- [x] **JOIN & NULL predicates**: Create `users` + `posts` with nullable column, verify `INNER JOIN`, `LEFT JOIN`, `csqlite_where_is_null`, `csqlite_where_is_not_null`, and qualified columns.
- [x] **Default connection & row accessors**: Connect via `csqlite_connect(":memory:")`, verify all 5 SQLite types through `csqlite_row_*` (including `BLOB`, zero-length `BLOB`, `NULL`, and out-of-range/NULL safety), run `csqlite_query_each` & `csqlite_count`, and disconnect cleanly.
- [x] **Empty result & early abort**: Empty result yields `CSQLITE_OK` with 0 rows and `count == 0`; callback returning `CSQLITE_ERR_RANGE` aborts early and propagates `CSQLITE_ERR_RANGE`.
- [x] **SQL injection blocked**: Injection strings in `table`, `column`, `join`, and `order_by` fail with `CSQLITE_ERR_INVALID_ARG`; injection strings in `WHERE` values are bound safely as literals.
- [x] **Error paths & sticky status**: Verify `NULL` args, `or_where` before `where` (`CSQLITE_ERR_STATE`), negative `limit`/`offset` (`CSQLITE_ERR_RANGE`), disconnected default execution (`CSQLITE_ERR_STATE`), sticky status persistence, and `csqlite_query_free(NULL)`.
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`, `stmt`) and new (`query_select`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
