#ifndef CSQLITE_CONNECTION_H
#define CSQLITE_CONNECTION_H

#include <stdbool.h>
#include <stdint.h>

#include "csqlite/error.h"

/*
 * Opaque database connection handle encapsulating a sqlite3* session.
 * Created by csqlite_open() (or managed implicitly via csqlite_connect()).
 */
typedef struct csqlite_conn csqlite_conn;

/*
 * Transaction callbacks borrow the connection until they return.
 * Closing it, explicitly controlling transactions, or issuing transaction/
 * savepoint SQL during the callback returns CSQLITE_ERR_STATE. If SQLite
 * automatically rolls back, further SQL in the callback is rejected.
 * A failed commit triggers rollback if still active and preserves the commit
 * status and SQLite error message when allocation permits.
 * Returning CSQLITE_OK commits the transaction; any other status triggers
 * an automatic rollback and is returned back to the caller.
 */
typedef csqlite_status (*csqlite_tx_fn)(csqlite_conn *conn, void *ctx);

/*
 * Opens the implicit default database connection at `path` (supports file
 * paths and ":memory:") with foreign key enforcement enabled.
 *
 * Returns CSQLITE_ERR_STATE if a default connection is already open.
 * Release the session via csqlite_disconnect().
 */
csqlite_status csqlite_connect(const char *path);

/*
 * Closes the implicit default database connection.
 * Passing when disconnected is a safe no-op that returns CSQLITE_OK.
 * Returns CSQLITE_ERR_STATE during a transaction callback on this connection
 * or if SQLite reports active/unfinalized statements,
 * leaving the default connection intact.
 */
csqlite_status csqlite_disconnect(void);

/*
 * Returns the active implicit default connection, or NULL when disconnected.
 * Borrowed handle owned by the library; release via csqlite_disconnect().
 */
csqlite_conn *csqlite_default_conn(void);

/*
 * Returns the latest SQLite error message on the default connection,
 * or "no active connection" when disconnected.
 * The returned string is owned by the connection, SQLite, or static storage.
 * It must not be freed.
 */
const char *csqlite_error(void);

/*
 * Opens an explicit SQLite database handle at `path` (supports file paths and
 * ":memory:") with foreign key enforcement enabled (PRAGMA foreign_keys = ON).
 *
 * Ownership: On CSQLITE_OK, `*out_conn` receives a heap-allocated handle
 * owned by the caller, who must release it with csqlite_close().
 * On any failure, `*out_conn` is set to NULL (when `out_conn != NULL`).
 */
csqlite_status csqlite_open(const char *path, csqlite_conn **out_conn);

/*
 * Closes an explicit database connection and frees `conn`.
 * Passing NULL is a safe no-op that returns CSQLITE_OK.
 * If `conn` happens to be the active default connection, the default pointer
 * is also cleared to NULL on success.
 * Returns CSQLITE_ERR_STATE during a transaction callback on this connection
 * or if SQLite reports active/unfinalized statements,
 * leaving `conn` open so the caller can finalize statements and retry.
 */
csqlite_status csqlite_close(csqlite_conn *conn);

/*
 * Returns the latest SQLite error message associated with `conn`.
 * Returns "no active connection" if `conn` is NULL or not open.
 * The returned string is borrowed from the connection or SQLite (or static).
 * It must not be freed; it remains valid until the next SQLite API call on the connection or close.
 */
const char *csqlite_last_error(const csqlite_conn *conn);

/*
 * Use single quotes for strings. Double quotes delimit identifiers only.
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
 * Executes `fn(conn, ctx)` inside a transaction on the implicit default
 * connection: begins automatically, commits if `fn` returns CSQLITE_OK,
 * or rolls back automatically on any other status (returning `fn`'s status).
 * Returns CSQLITE_ERR_STATE if no default connection is active.
 */
csqlite_status csqlite_transaction(csqlite_tx_fn fn, void *ctx);

/*
 * Executes `fn(conn, ctx)` inside a transaction on the explicit handle `conn`:
 * begins automatically, commits if `fn` returns CSQLITE_OK, or rolls back
 * automatically on any other status (returning `fn`'s status).
 */
csqlite_status csqlite_transaction_on(csqlite_conn *conn,
                                      csqlite_tx_fn fn,
                                      void *ctx);

/*
 * Starts an explicit SQLite transaction (BEGIN TRANSACTION).
 * Returns CSQLITE_ERR_STATE if a transaction or callback is already active.
 */
csqlite_status csqlite_begin(csqlite_conn *conn);

/*
 * Commits the currently active transaction on `conn`.
 * Returns CSQLITE_ERR_STATE if no transaction is active or during a callback.
 */
csqlite_status csqlite_commit(csqlite_conn *conn);

/*
 * Rolls back the currently active transaction on `conn`, reverting
 * uncommitted changes. Returns CSQLITE_ERR_STATE if no transaction is active or during a callback.
 */
csqlite_status csqlite_rollback(csqlite_conn *conn);

/*
 * Returns true if `conn` currently has an active (non-autocommit) transaction,
 * or false if `conn` is NULL or in autocommit mode.
 */
bool csqlite_in_transaction(const csqlite_conn *conn);

#endif /* CSQLITE_CONNECTION_H */
