#include "stmt.h"

#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"

#define CSQLITE_PARAM_LIST_INIT_CAP 8U

static bool is_ascii_space(unsigned char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' ||
           ch == '\r' || ch == '\f' || ch == '\v';
}

/*
 * Ensures `list` can hold at least one more parameter entry.
 * Both `items` and `owned_bufs` are reallocated cleanly without losing old data.
 */
static csqlite_status param_list_grow(csqlite_param_list *list)
{
    size_t new_cap = 0;
    csqlite_value *new_items = NULL;
    void **new_bufs = NULL;

    if (list->count < list->cap) {
        return CSQLITE_OK;
    }

    if (list->cap == 0) {
        new_cap = CSQLITE_PARAM_LIST_INIT_CAP;
    } else if (list->cap > SIZE_MAX / 2U) {
        return CSQLITE_ERR_RANGE;
    } else {
        new_cap = list->cap * 2U;
    }

    if (new_cap > SIZE_MAX / sizeof(*new_items) ||
        new_cap > SIZE_MAX / sizeof(*new_bufs)) {
        return CSQLITE_ERR_RANGE;
    }

    new_items = (csqlite_value *)realloc(list->items,
                                         new_cap * sizeof(*new_items));
    if (new_items == NULL) {
        return CSQLITE_ERR_NOMEM;
    }
    list->items = new_items;

    new_bufs = (void **)realloc(list->owned_bufs, new_cap * sizeof(*new_bufs));
    if (new_bufs == NULL) {
        /* Note: `list->items` already holds valid larger storage; keep `cap` unchanged. */
        return CSQLITE_ERR_NOMEM;
    }
    list->owned_bufs = new_bufs;
    list->cap = new_cap;

    return CSQLITE_OK;
}

void csqlite_param_list_init(csqlite_param_list *list)
{
    if (list == NULL) {
        return;
    }

    list->items = NULL;
    list->owned_bufs = NULL;
    list->count = 0;
    list->cap = 0;
}

void csqlite_param_list_destroy(csqlite_param_list *list)
{
    size_t i = 0;

    if (list == NULL) {
        return;
    }

    if (list->owned_bufs != NULL) {
        for (i = 0; i < list->count; i++) {
            free(list->owned_bufs[i]);
        }
        free(list->owned_bufs);
    }

    free(list->items);
    list->items = NULL;
    list->owned_bufs = NULL;
    list->count = 0;
    list->cap = 0;
}

csqlite_status csqlite_param_list_push(csqlite_param_list *list, csqlite_value val)
{
    void *owned = NULL;
    size_t len = 0;
    csqlite_status st = CSQLITE_OK;

    if (list == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    switch (val.type) {
    case CSQLITE_VAL_NULL:
    case CSQLITE_VAL_INT:
        break;
    case CSQLITE_VAL_REAL:
        if (isnan(val.as.f64)) {
            return CSQLITE_ERR_RANGE;
        }
        break;

    case CSQLITE_VAL_TEXT:
        if (val.as.text == NULL) {
            return CSQLITE_ERR_INVALID_ARG;
        }
        len = strlen(val.as.text);
        if (len > (size_t)INT_MAX) {
            return CSQLITE_ERR_RANGE;
        }
        /* Manual malloc + memcpy keeps the build strictly ISO C11 (no strdup). */
        owned = malloc(len + 1U);
        if (owned == NULL) {
            return CSQLITE_ERR_NOMEM;
        }
        memcpy(owned, val.as.text, len + 1U);
        val.as.text = (const char *)owned;
        break;

    case CSQLITE_VAL_BLOB:
        if (val.as.blob.data == NULL && val.as.blob.size > 0U) {
            return CSQLITE_ERR_INVALID_ARG;
        }
        if (val.as.blob.size > (size_t)INT_MAX) {
            return CSQLITE_ERR_RANGE;
        }
        if (val.as.blob.size > 0U) {
            owned = malloc(val.as.blob.size);
            if (owned == NULL) {
                return CSQLITE_ERR_NOMEM;
            }
            memcpy(owned, val.as.blob.data, val.as.blob.size);
            val.as.blob.data = owned;
        } else {
            /* Keep a non-NULL sentinel so SQLite binds a 0-byte BLOB, not NULL. */
            val.as.blob.data = "";
        }
        break;

    default:
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = param_list_grow(list);
    if (st != CSQLITE_OK) {
        free(owned);
        return st;
    }

    list->items[list->count] = val;
    list->owned_bufs[list->count] = owned;
    list->count++;
    return CSQLITE_OK;
}

size_t csqlite_param_list_count(const csqlite_param_list *list)
{
    if (list == NULL) {
        return 0;
    }

    return list->count;
}

const csqlite_value *csqlite_param_list_get(const csqlite_param_list *list,
                                            size_t index)
{
    if (list == NULL || index >= list->count) {
        return NULL;
    }

    return &list->items[index];
}

/*
 * Allows at most optional whitespace, one trailing semicolon, and whitespace
 * after the first SQL statement. Rejects stacked multi-statement SQL strings.
 */
static bool tail_is_empty(const char *tail)
{
    if (tail == NULL) {
        return true;
    }

    while (*tail != '\0' && is_ascii_space((unsigned char)*tail)) {
        tail++;
    }

    if (*tail == ';') {
        tail++;
        while (*tail != '\0' && is_ascii_space((unsigned char)*tail)) {
            tail++;
        }
    }

    return *tail == '\0';
}

static csqlite_status bind_one_param(sqlite3_stmt *stmt,
                                     int idx,
                                     const csqlite_value *val)
{
    int rc = SQLITE_OK;

    switch (val->type) {
    case CSQLITE_VAL_NULL:
        rc = sqlite3_bind_null(stmt, idx);
        break;

    case CSQLITE_VAL_INT:
        rc = sqlite3_bind_int64(stmt, idx, (sqlite3_int64)val->as.i64);
        break;

    case CSQLITE_VAL_REAL:
        rc = sqlite3_bind_double(stmt, idx, val->as.f64);
        break;

    case CSQLITE_VAL_TEXT:
        rc = sqlite3_bind_text(stmt, idx, val->as.text,
                               (int)strlen(val->as.text), SQLITE_TRANSIENT);
        break;

    case CSQLITE_VAL_BLOB:
        rc = sqlite3_bind_blob(stmt, idx,
                               val->as.blob.size > 0U ? val->as.blob.data : "",
                               (int)val->as.blob.size, SQLITE_TRANSIENT);
        break;

    default:
        return CSQLITE_ERR_INVALID_ARG;
    }

    return csqlite_map_sqlite_err(rc);
}

static csqlite_status prepare_and_bind(csqlite_conn *conn,
                                       const char *sql,
                                       const csqlite_param_list *params,
                                       sqlite3_stmt **out_stmt)
{
    sqlite3_stmt *stmt = NULL;
    const char *tail = NULL;
    int rc = SQLITE_OK;
    int expected = 0;
    size_t provided = 0;
    size_t i = 0;
    csqlite_status st = CSQLITE_OK;

    *out_stmt = NULL;

    if (conn == NULL || conn->db == NULL || sql == NULL || sql[0] == '\0') {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = csqlite_before_sql(conn);
    if (st != CSQLITE_OK) {
        return st;
    }

    rc = sqlite3_prepare_v2(conn->db, sql, -1, &stmt, &tail);
    if (rc != SQLITE_OK) {
        return csqlite_map_sqlite_err(rc);
    }

    /* Whitespace-only or comment-only SQL yields rc == SQLITE_OK and stmt == NULL. */
    if (stmt == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (!tail_is_empty(tail)) {
        st = CSQLITE_ERR_INVALID_ARG;
        goto fail;
    }

    provided = (params != NULL) ? params->count : 0U;
    expected = sqlite3_bind_parameter_count(stmt);
    if (expected < 0 || provided != (size_t)expected) {
        st = CSQLITE_ERR_INVALID_ARG;
        goto fail;
    }

    for (i = 0; i < provided; i++) {
        st = bind_one_param(stmt, (int)(i + 1U), &params->items[i]);
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    *out_stmt = stmt;
    return CSQLITE_OK;

fail:
    sqlite3_finalize(stmt);
    return st;
}

csqlite_status csqlite_stmt_exec(csqlite_conn *conn,
                                 const char *sql,
                                 const csqlite_param_list *params)
{
    sqlite3_stmt *stmt = NULL;
    csqlite_status st = CSQLITE_OK;
    int rc = SQLITE_OK;

    st = prepare_and_bind(conn, sql, params, &stmt);
    if (st != CSQLITE_OK) {
        return st;
    }

    do {
        rc = sqlite3_step(stmt);
    } while (rc == SQLITE_ROW);

    st = (rc == SQLITE_DONE) ? CSQLITE_OK : csqlite_map_sqlite_err(rc);
    sqlite3_finalize(stmt);
    return st;
}

csqlite_status csqlite_stmt_query(csqlite_conn *conn,
                                  const char *sql,
                                  const csqlite_param_list *params,
                                  csqlite_row_cb on_row,
                                  void *ctx)
{
    sqlite3_stmt *stmt = NULL;
    csqlite_status st = CSQLITE_OK;
    int rc = SQLITE_OK;

    if (on_row == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = prepare_and_bind(conn, sql, params, &stmt);
    if (st != CSQLITE_OK) {
        return st;
    }

    for (;;) {
        rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
            st = on_row(stmt, ctx);
            if (st != CSQLITE_OK) {
                break;
            }
        } else if (rc == SQLITE_DONE) {
            st = CSQLITE_OK;
            break;
        } else {
            st = csqlite_map_sqlite_err(rc);
            break;
        }
    }

    sqlite3_finalize(stmt);
    return st;
}
