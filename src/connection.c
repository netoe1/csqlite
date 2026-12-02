#include "internal.h"

#include <stdlib.h>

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
        return CSQLITE_ERR_STATE;
    case SQLITE_RANGE:
        return CSQLITE_ERR_RANGE;
    default:
        return CSQLITE_ERR_SQL;
    }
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

    /* SQLite disables foreign key enforcement by default per connection. */
    rc = sqlite3_exec(conn->db, "PRAGMA foreign_keys = ON;", NULL, NULL, &errmsg);
    if (errmsg != NULL) {
        sqlite3_free(errmsg);
        errmsg = NULL;
    }
    if (rc != SQLITE_OK) {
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

    if (conn->db != NULL) {
        rc = sqlite3_close(conn->db);
        if (rc != SQLITE_OK) {
            /* Keep `conn` intact when SQLITE_BUSY prevents closing. */
            return CSQLITE_ERR_STATE;
        }
        conn->db = NULL;
    }

    free(conn);
    return CSQLITE_OK;
}

const char *csqlite_last_error(const csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return "no active connection";
    }

    return sqlite3_errmsg(conn->db);
}

csqlite_status csqlite_exec(csqlite_conn *conn, const char *sql)
{
    int rc = SQLITE_OK;
    char *errmsg = NULL;

    if (conn == NULL || conn->db == NULL || sql == NULL || sql[0] == '\0') {
        return CSQLITE_ERR_INVALID_ARG;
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

    if (csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "BEGIN TRANSACTION;");
}

csqlite_status csqlite_commit(csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (!csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "COMMIT;");
}

csqlite_status csqlite_rollback(csqlite_conn *conn)
{
    if (conn == NULL || conn->db == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (!csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_exec(conn, "ROLLBACK;");
}
