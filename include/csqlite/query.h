#ifndef CSQLITE_QUERY_H
#define CSQLITE_QUERY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/value.h"

/*
 * Opaque composable SQL query builder (SELECT, INSERT, UPDATE, DELETE).
 * Created with csqlite_query_select() / _insert() / _update() / _delete()
 * and released with csqlite_query_free().
 */
typedef struct csqlite_query csqlite_query;

/*
 * Read-only view of the current SQLite result row passed into
 * csqlite_query_row_cb. Borrowed handle valid only during the callback.
 */
typedef struct csqlite_row csqlite_row;

/* Supported comparison operators for WHERE predicates. */
typedef enum csqlite_op {
    CSQLITE_OP_EQ = 0,     /* = ? */
    CSQLITE_OP_NEQ,        /* != ? */
    CSQLITE_OP_LT,         /* < ? */
    CSQLITE_OP_LTE,        /* <= ? */
    CSQLITE_OP_GT,         /* > ? */
    CSQLITE_OP_GTE,        /* >= ? */
    CSQLITE_OP_LIKE,       /* LIKE ? */
    CSQLITE_OP_IS_NULL,    /* IS NULL (no bound parameter) */
    CSQLITE_OP_IS_NOT_NULL /* IS NOT NULL (no bound parameter) */
} csqlite_op;

/* Sort order directions for ORDER BY clauses. */
typedef enum csqlite_sort_dir {
    CSQLITE_ASC = 0,
    CSQLITE_DESC
} csqlite_sort_dir;

/* Supported SQL JOIN types. */
typedef enum csqlite_join_type {
    CSQLITE_JOIN_INNER = 0,
    CSQLITE_JOIN_LEFT
} csqlite_join_type;

/*
 * Row callback invoked once per matching row during csqlite_query_each*().
 * Returning any status other than CSQLITE_OK stops iteration early and
 * returns that status to the caller.
 */
typedef csqlite_status (*csqlite_query_row_cb)(const csqlite_row *row, void *ctx);

/*
 * Allocates a new SELECT query targeting `table`.
 * Validates `table` as a safe SQL identifier; returns NULL on invalid name or OOM.
 * Caller owns the returned builder and must release it with csqlite_query_free().
 */
csqlite_query *csqlite_query_select(const char *table);

/*
 * Allocates a new INSERT query targeting `table`.
 * Validates `table` as a safe SQL identifier; returns NULL on invalid name or OOM.
 */
csqlite_query *csqlite_query_insert(const char *table);

/*
 * Allocates a new UPDATE query targeting `table`.
 * Validates `table` as a safe SQL identifier; returns NULL on invalid name or OOM.
 */
csqlite_query *csqlite_query_update(const char *table);

/*
 * Allocates a new DELETE query targeting `table`.
 * Validates `table` as a safe SQL identifier; returns NULL on invalid name or OOM.
 */
csqlite_query *csqlite_query_delete(const char *table);

/* Frees `q` and all owned SQL/parameter buffers. Safe no-op on NULL. */
void csqlite_query_free(csqlite_query *q);

/*
 * Returns the latched builder error on `q`, or CSQLITE_OK if healthy.
 * Execution argument errors do not latch a builder error.
 * Returns CSQLITE_ERR_INVALID_ARG if `q` is NULL.
 */
csqlite_status csqlite_query_status(const csqlite_query *q);

/*
 * Adds a column/value assignment to an INSERT or UPDATE query:
 * - On INSERT: appends column and "?" placeholder to INSERT INTO ... VALUES (...)
 * - On UPDATE: appends `"column" = ?` to the SET clause
 * `column` must be a single unqualified identifier; returns CSQLITE_ERR_STATE
 * if called on a SELECT or DELETE query. Duplicate columns (ASCII case-
 * insensitive) return CSQLITE_ERR_INVALID_ARG without adding an assignment.
 * NaN values return CSQLITE_ERR_RANGE.
 */
csqlite_status csqlite_query_set(csqlite_query *q,
                                 const char *column,
                                 csqlite_value val);

/*
 * Explicitly permits an UPDATE or DELETE query to execute without a WHERE
 * clause. Without this opt-in, unfiltered writes fail with CSQLITE_ERR_STATE.
 * Returns CSQLITE_ERR_STATE if called on a SELECT or INSERT query.
 */
csqlite_status csqlite_query_allow_unfiltered(csqlite_query *q);

/* Adds a column to the SELECT projection list (defaults to "*" if omitted). */
csqlite_status csqlite_query_column(csqlite_query *q, const char *column);

/* Appends an INNER JOIN or LEFT JOIN clause: `<type> JOIN <table> ON <left_col> = <right_col>`. */
csqlite_status csqlite_query_join(csqlite_query *q,
                                  csqlite_join_type type,
                                  const char *table,
                                  const char *left_col,
                                  const char *right_col);

/* Appends a WHERE predicate (joined with AND if predicates already exist). */
csqlite_status csqlite_query_where(csqlite_query *q,
                                   const char *column,
                                   csqlite_op op,
                                   csqlite_value val);

/* Appends an AND WHERE predicate. */
csqlite_status csqlite_query_and_where(csqlite_query *q,
                                       const char *column,
                                       csqlite_op op,
                                       csqlite_value val);

/* Appends an OR WHERE predicate; requires at least one existing predicate. */
csqlite_status csqlite_query_or_where(csqlite_query *q,
                                      const char *column,
                                      csqlite_op op,
                                      csqlite_value val);

/* Fluent shorthand WHERE helpers (all delegate to csqlite_query_where). */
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

/* Appends an ORDER BY term (`"column" ASC|DESC`). */
csqlite_status csqlite_order_by(csqlite_query *q,
                                const char *column,
                                csqlite_sort_dir dir);

/* Sets a non-negative LIMIT on returned rows. */
csqlite_status csqlite_limit(csqlite_query *q, int64_t limit);

/* Sets a non-negative OFFSET on returned rows. */
csqlite_status csqlite_offset(csqlite_query *q, int64_t offset);

/*
 * Builds and returns the parameterized SQL string for `q`, or NULL if `q`
 * is NULL or in an error state. Borrowed pointer owned by `q`.
 */
const char *csqlite_query_sql(csqlite_query *q);

/* Returns the number of bound parameters currently held by `q` (0 if NULL). */
size_t csqlite_query_param_count(const csqlite_query *q);

/*
 * Executes `q` against the implicit default connection, invoking `on_row`
 * for every matching row. Returns CSQLITE_ERR_STATE if disconnected.
 */
csqlite_status csqlite_query_each(csqlite_query *q,
                                  csqlite_query_row_cb on_row,
                                  void *ctx);

/*
 * Executes `q` against explicit connection `conn`, invoking `on_row`
 * for every matching row.
 */
csqlite_status csqlite_query_each_on(csqlite_conn *conn,
                                     csqlite_query *q,
                                     csqlite_query_row_cb on_row,
                                     void *ctx);

/*
 * Counts all rows matching `q`'s FROM/JOIN/WHERE clauses (ignoring ORDER BY,
 * LIMIT, and OFFSET) on the implicit default connection.
 */
csqlite_status csqlite_count(csqlite_query *q, int64_t *out_count);

/*
 * Counts all rows matching `q`'s FROM/JOIN/WHERE clauses (ignoring ORDER BY,
 * LIMIT, and OFFSET) on explicit connection `conn`.
 */
csqlite_status csqlite_count_on(csqlite_conn *conn,
                                csqlite_query *q,
                                int64_t *out_count);

/*
 * Executes an INSERT, UPDATE, or DELETE query on the implicit default connection.
 * Returns CSQLITE_ERR_STATE if disconnected, if `q` is a SELECT query, or if
 * required clauses (SET or WHERE/allow_unfiltered) are missing.
 */
csqlite_status csqlite_query_exec(csqlite_query *q);

/*
 * Executes an INSERT, UPDATE, or DELETE query on explicit connection `conn`.
 * Returns CSQLITE_ERR_STATE if `q` is a SELECT query or missing required clauses.
 */
csqlite_status csqlite_query_exec_on(csqlite_conn *conn, csqlite_query *q);

/* Returns the number of columns in `row`, or 0 if `row` is NULL. */
int csqlite_row_col_count(const csqlite_row *row);

/* Returns the column name at 0-based `col`, or NULL if out of bounds. */
const char *csqlite_row_col_name(const csqlite_row *row, int col);

/* Returns true if `col` is SQL NULL (or if `row` / `col` is invalid). */
bool csqlite_row_is_null(const csqlite_row *row, int col);

/* Returns the 64-bit integer value at `col`, or 0 if invalid/NULL. */
int64_t csqlite_row_int(const csqlite_row *row, int col);

/* Returns the double value at `col`, or 0.0 if invalid/NULL. */
double csqlite_row_real(const csqlite_row *row, int col);

/*
 * Returns the UTF-8 text pointer at `col` (borrowed from SQLite until the
 * next step/finalize), or NULL if `col` is SQL NULL or invalid.
 */
const char *csqlite_row_text(const csqlite_row *row, int col);

/*
 * Returns the BLOB data pointer at `col` and writes its byte size to `*out_size`.
 * For zero-length BLOBs, returns a non-NULL empty sentinel with `*out_size = 0`.
 * Returns NULL with `*out_size = 0` when `col` is SQL NULL or invalid.
 */
const void *csqlite_row_blob(const csqlite_row *row, int col, size_t *out_size);

#endif /* CSQLITE_QUERY_H */
