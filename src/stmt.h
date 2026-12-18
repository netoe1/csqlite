#ifndef CSQLITE_STMT_H
#define CSQLITE_STMT_H

#include <stddef.h>
#include <sqlite3.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/value.h"

/*
 * Internal growable parameter list owning deep copies of pushed TEXT/BLOB
 * buffers so callers can freely discard source buffers after pushing.
 */
typedef struct csqlite_param_list {
    csqlite_value *items;
    void **owned_bufs; /* Parallel heap buffers owned for TEXT/BLOB deep copies */
    size_t count;
    size_t cap;
} csqlite_param_list;

/*
 * Internal row callback invoked once per SQLITE_ROW during csqlite_stmt_query().
 * Returning any non-CSQLITE_OK status aborts iteration and propagates that status.
 */
typedef csqlite_status (*csqlite_row_cb)(sqlite3_stmt *stmt, void *ctx);

/* Zero-initializes `list`. Safe no-op if `list` is NULL. */
void csqlite_param_list_init(csqlite_param_list *list);

/* Frees all owned parameter buffers and arrays; safe on NULL and repeatable. */
void csqlite_param_list_destroy(csqlite_param_list *list);

/*
 * Appends `val` to `list`, deep-copying TEXT and non-empty BLOB payloads.
 * Leaves `list` intact on error.
 */
csqlite_status csqlite_param_list_push(csqlite_param_list *list, csqlite_value val);

/* Returns the number of parameters in `list`, or 0 if `list` is NULL. */
size_t csqlite_param_list_count(const csqlite_param_list *list);

/* Returns a borrowed pointer to item `index`, or NULL if out of bounds. */
const csqlite_value *csqlite_param_list_get(const csqlite_param_list *list,
                                            size_t index);

/*
 * Prepares a single SQL statement, binds positional parameters from `params`
 * (or 0 parameters when `params` is NULL), steps it to completion, and
 * always finalizes the SQLite statement.
 */
csqlite_status csqlite_stmt_exec(csqlite_conn *conn,
                                 const char *sql,
                                 const csqlite_param_list *params);

/*
 * Prepares a single SQL statement, binds positional parameters from `params`,
 * invokes `on_row(stmt, ctx)` for every result row, and always finalizes
 * the SQLite statement.
 */
csqlite_status csqlite_stmt_query(csqlite_conn *conn,
                                  const char *sql,
                                  const csqlite_param_list *params,
                                  csqlite_row_cb on_row,
                                  void *ctx);

#endif /* CSQLITE_STMT_H */
