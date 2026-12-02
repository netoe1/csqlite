#ifndef CSQLITE_CONNECTION_H
#define CSQLITE_CONNECTION_H

#include <stdbool.h>
#include <stdint.h>

#include "csqlite/error.h"

/*
 * Opaque database connection handle encapsulating a sqlite3* session.
 * Created by csqlite_open() and released by csqlite_close().
 */
typedef struct csqlite_conn csqlite_conn;

/*
 * Opens a SQLite database at `path` (supports file paths and ":memory:")
 * with foreign key enforcement enabled (PRAGMA foreign_keys = ON).
 *
 * Ownership: On CSQLITE_OK, `*out_conn` receives a heap-allocated handle
 * owned by the caller, who must release it with csqlite_close().
 * On any failure, `*out_conn` is set to NULL (when `out_conn != NULL`).
 */
csqlite_status csqlite_open(const char *path, csqlite_conn **out_conn);

/*
 * Closes the database connection and frees `conn`.
 * Passing NULL is a safe no-op that returns CSQLITE_OK.
 * Returns CSQLITE_ERR_STATE if SQLite reports active/unfinalized statements,
 * leaving `conn` open so the caller can finalize statements and retry.
 */
csqlite_status csqlite_close(csqlite_conn *conn);

/*
 * Returns the latest SQLite error message associated with `conn`.
 * Returns "no active connection" if `conn` is NULL or not open.
 * The returned string is owned by SQLite (or static) and must not be freed;
 * it remains valid until the next SQLite API call on `conn`.
 */
const char *csqlite_last_error(const csqlite_conn *conn);

/*
 * Executes non-parameterized SQL (intended for DDL statements and pragmas).
 * Do not pass interpolated user data; use the parameterized Query Builder
 * for runtime values.
 */
csqlite_status csqlite_exec(csqlite_conn *conn, const char *sql);

/*
 * Returns the rowid of the most recent successful INSERT on `conn`,
 * or 0 if `conn` is NULL or no rows have been inserted.
 */
int64_t csqlite_last_insert_rowid(const csqlite_conn *conn);

/*
 * Returns the number of rows modified by the most recent INSERT, UPDATE,
 * or DELETE statement on `conn`, or 0 if `conn` is NULL.
 */
int csqlite_changes(const csqlite_conn *conn);

/*
 * Starts an explicit SQLite transaction (BEGIN TRANSACTION).
 * Returns CSQLITE_ERR_STATE if a transaction is already active on `conn`.
 */
csqlite_status csqlite_begin(csqlite_conn *conn);

/*
 * Commits the currently active transaction on `conn`.
 * Returns CSQLITE_ERR_STATE if no transaction is active.
 */
csqlite_status csqlite_commit(csqlite_conn *conn);

/*
 * Rolls back the currently active transaction on `conn`, reverting
 * uncommitted changes. Returns CSQLITE_ERR_STATE if no transaction is active.
 */
csqlite_status csqlite_rollback(csqlite_conn *conn);

/*
 * Returns true if `conn` currently has an active (non-autocommit) transaction,
 * or false if `conn` is NULL or in autocommit mode.
 */
bool csqlite_in_transaction(const csqlite_conn *conn);

#endif /* CSQLITE_CONNECTION_H */
