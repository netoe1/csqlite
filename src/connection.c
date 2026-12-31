#include "internal.h"

#include <stdlib.h>

#if SQLITE_VERSION_NUMBER < 3029000
#error "csqlite requires SQLite 3.29.0 or newer"
#endif

/*
 * Process-wide implicit default connection used by csqlite_connect() /
 * csqlite_disconnect() / csqlite_transaction(). Kept synchronized with
 * csqlite_close() so direct closes never leave a dangling pointer.
 */
static csqlite_conn *g_default_conn = NULL;

csqlite_status csqlite_map_sqlite_err(int sqlite_rc)
{
    /* Mask off extended SQLite error bits to inspect the primary result code. */
    int base_rc = sqlite_rc & 0xFF;

    switch (base_rc) {
    case SQLITE_OK:
        return CSQLITE_OK;
    case SQLITE_CONSTRAINT:
        return CSQLITE_ERR_CONSTRAINT;
    case SQLITE_NOMEM:
        return CSQLITE_ERR_NOMEM;
    case SQLITE_IOERR:
        return CSQLITE_ERR_IO;
    case SQLITE_BUSY:
    case SQLITE_AUTH:
        return CSQLITE_ERR_STATE;
    case SQLITE_RANGE:
        return CSQLITE_ERR_RANGE;
    default:
        return CSQLITE_ERR_SQL;
    }
}

/* SQLite checks every prepared statement, including statements in sqlite3_exec(). */
static int authorize_transaction(void *ctx, int action, const char *a,
                                 const char *b, const char *db, const char *trigger)
{
    csqlite_conn *conn = ctx;
    (void)a;
    (void)b;
    (void)db;
    (void)trigger;
    if (conn->in_tx_callback &&
        (action == SQLITE_TRANSACTION || action == SQLITE_SAVEPOINT)) {
        return SQLITE_DENY;
    }
    return SQLITE_OK;
}

csqlite_status csqlite_before_sql(csqlite_conn *conn)
{
    sqlite3_free(conn->saved_error);
    conn->saved_error = NULL;
    if (conn->in_tx_callback && !csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }
    return CSQLITE_OK;
}

csqlite_status csqlite_connect(const char *path)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    if (g_default_conn != NULL) {
        return CSQLITE_ERR_STATE;
    }

    st = csqlite_open(path, &conn);
    if (st != CSQLITE_OK) {
        return st;
    }

    g_default_conn = conn;
    return CSQLITE_OK;
}

csqlite_status csqlite_disconnect(void)
{
    if (g_default_conn == NULL) {
        return CSQLITE_OK;
    }

    return csqlite_close(g_default_conn);
}

csqlite_conn *csqlite_default_conn(void)
{
    return g_default_conn;
}

const char *csqlite_error(void)
{
    return csqlite_last_error(g_default_conn);
}

csqlite_status csqlite_open(const char *path, csqlite_conn **out_conn)
{
    csqlite_conn *conn = NULL;
    int rc = SQLITE_OK;
    char *errmsg = NULL;

    /* Guarantee deterministic output even on early validation failures. */
    if (out_conn != NULL) {
        *out_conn = NULL;
    }

    if (path == NULL || path[0] == '\0' || out_conn == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    conn = (csqlite_conn *)calloc(1, sizeof(*conn));
    if (conn == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    rc = sqlite3_open_v2(path, &conn->db,
                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (rc != SQLITE_OK) {
        goto fail;
    }

    /* Unknown quoted columns must never fall back to string literals. */
    if (sqlite3_libversion_number() < 3029000 ||
        sqlite3_db_config(conn->db, SQLITE_DBCONFIG_DQS_DML, 0, (int *)NULL) != SQLITE_OK ||
        sqlite3_db_config(conn->db, SQLITE_DBCONFIG_DQS_DDL, 0, (int *)NULL) != SQLITE_OK) {
        goto fail;
    }

    /* SQLite disables foreign key enforcement by default per connection. */
    rc = sqlite3_exec(conn->db, "PRAGMA foreign_keys = ON;", NULL, NULL, &errmsg);
    if (errmsg != NULL) {
        sqlite3_free(errmsg);
        errmsg = NULL;
    }
    if (rc != SQLITE_OK) {
        goto fail;
    }

    if (sqlite3_set_authorizer(conn->db, authorize_transaction, conn) != SQLITE_OK) {
        goto fail;
    }

    *out_conn = conn;
    return CSQLITE_OK;

fail:
    /*
     * sqlite3_open_v2() may allocate a handle even when returning an error;
     * always close it before releasing `conn`.
     */
    if (conn->db != NULL) {
        sqlite3_close(conn->db);
        conn->db = NULL;
    }
    free(conn);
    return CSQLITE_ERR_OPEN;
}

csqlite_status csqlite_close(csqlite_conn *conn)
{
    int rc = SQLITE_OK;

    if (conn == NULL) {
        return CSQLITE_OK;
    }

    if (conn->in_tx_callback) {
        return CSQLITE_ERR_STATE;
    }

    if (conn->db != NULL) {
        rc = sqlite3_close(conn->db);
        if (rc != SQLITE_OK) {
            /* Keep `conn` intact when SQLITE_BUSY prevents closing. */
            return CSQLITE_ERR_STATE;
        }
        conn->db = NULL;
    }

    if (conn == g_default_conn) {
        g_default_conn = NULL;
    }

    sqlite3_free(conn->saved_error);
    free(conn);
    return CSQLITE_OK;
}

const char *csqlite_last_error(const csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return "no active connection";
    }

    return conn->saved_error != NULL ? conn->saved_error : sqlite3_errmsg(conn->db);
}

csqlite_status csqlite_exec(csqlite_conn *conn, const char *sql)
{
    int rc = SQLITE_OK;
    char *errmsg = NULL;

    if (conn == NULL || conn->db == NULL || sql == NULL || sql[0] == '\0') {
        return CSQLITE_ERR_INVALID_ARG;
    }

    csqlite_status st = csqlite_before_sql(conn);
    if (st != CSQLITE_OK) {
        return st;
    }

    rc = sqlite3_exec(conn->db, sql, NULL, NULL, &errmsg);
    if (errmsg != NULL) {
        sqlite3_free(errmsg);
    }

    return csqlite_map_sqlite_err(rc);
}

int64_t csqlite_last_insert_rowid(const csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return 0;
    }

    return (int64_t)sqlite3_last_insert_rowid(conn->db);
}

int csqlite_changes(const csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return 0;
    }

    return sqlite3_changes(conn->db);
}

bool csqlite_in_transaction(const csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return false;
    }

    /* SQLite autocommit mode is 0 whenever an explicit transaction is active. */
    return sqlite3_get_autocommit(conn->db) == 0;
}

csqlite_status csqlite_begin(csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (conn->in_tx_callback || csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "BEGIN TRANSACTION;");
}

csqlite_status csqlite_commit(csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (conn->in_tx_callback || !csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "COMMIT;");
}

csqlite_status csqlite_rollback(csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (conn->in_tx_callback || !csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "ROLLBACK;");
}

csqlite_status csqlite_transaction_on(csqlite_conn *conn,
                                      csqlite_tx_fn fn,
                                      void *ctx)
{
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL || conn->db == NULL || fn == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (conn->in_tx_callback) {
        return CSQLITE_ERR_STATE;
    }

    st = csqlite_begin(conn);
    if (st != CSQLITE_OK) {
        return st;
    }

    conn->in_tx_callback = true;
    st = fn(conn, ctx);
    conn->in_tx_callback = false;
    if (st == CSQLITE_OK) {
        st = csqlite_commit(conn);
    }

    /* Deferred constraints can leave a failed COMMIT active. Preserve the first error. */
    if (st != CSQLITE_OK && csqlite_in_transaction(conn)) {
        char *message = NULL;
        if (sqlite3_errcode(conn->db) != SQLITE_OK) {
            message = sqlite3_mprintf("%s", csqlite_last_error(conn));
        }
        (void)csqlite_rollback(conn);
        conn->saved_error = message;
    }
    return st;
}

csqlite_status csqlite_transaction(csqlite_tx_fn fn, void *ctx)
{
    if (fn == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (g_default_conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_transaction_on(g_default_conn, fn, ctx);
}
