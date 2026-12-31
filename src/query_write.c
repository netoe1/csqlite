#include "query_internal.h"

#include <string.h>

csqlite_query *csqlite_query_insert(const char *table)
{
    return csqlite_query_alloc(CSQLITE_QUERY_INSERT, table);
}

csqlite_query *csqlite_query_update(const char *table)
{
    return csqlite_query_alloc(CSQLITE_QUERY_UPDATE, table);
}

csqlite_query *csqlite_query_delete(const char *table)
{
    return csqlite_query_alloc(CSQLITE_QUERY_DELETE, table);
}

static csqlite_status append_insert_assignment(csqlite_query *q,
                                             const char *column)
{
    csqlite_sql_buf col_tmp;
    csqlite_status st = CSQLITE_OK;
    bool has_existing = csqlite_sql_buf_len(&q->cols_buf) > 0U;

    csqlite_sql_buf_init(&col_tmp);
    if (has_existing) {
        st = csqlite_sql_buf_append(&col_tmp, ", ");
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    st = csqlite_sql_buf_append_ident(&col_tmp, column);
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = csqlite_sql_buf_append(&q->cols_buf, csqlite_sql_buf_str(&col_tmp));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = csqlite_sql_buf_append(&q->values_buf, has_existing ? ", ?" : "?");

cleanup:
    csqlite_sql_buf_destroy(&col_tmp);
    return st;
}

static csqlite_status append_update_assignment(csqlite_query *q,
                                             const char *column)
{
    csqlite_sql_buf set_tmp;
    csqlite_status st = CSQLITE_OK;
    bool has_existing = csqlite_sql_buf_len(&q->set_buf) > 0U;

    csqlite_sql_buf_init(&set_tmp);
    if (has_existing) {
        st = csqlite_sql_buf_append(&set_tmp, ", ");
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    st = csqlite_sql_buf_append_ident(&set_tmp, column);
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = csqlite_sql_buf_append(&set_tmp, " = ?");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = csqlite_sql_buf_append(&q->set_buf, csqlite_sql_buf_str(&set_tmp));

cleanup:
    csqlite_sql_buf_destroy(&set_tmp);
    return st;
}

static char ascii_lower(char ch)
{
    return ch >= 'A' && ch <= 'Z' ? (char)(ch + ('a' - 'A')) : ch;
}

/* Assignment buffers contain only validated, quoted column identifiers. */
static bool has_assignment(const csqlite_query *q, const char *column)
{
    const csqlite_sql_buf *buf = q->kind == CSQLITE_QUERY_INSERT
        ? &q->cols_buf : &q->set_buf;
    const char *start = csqlite_sql_buf_str(buf);
    size_t column_len = strlen(column);
    while ((start = strchr(start, '"')) != NULL) {
        const char *end = strchr(++start, '"');
        size_t n = (size_t)(end - start);
        if (column_len == n) {
            size_t i = 0;
            while (i < n && ascii_lower(start[i]) == ascii_lower(column[i])) {
                i++;
            }
            if (i == n) {
                return true;
            }
        }
        start = end + 1;
    }
    return false;
}

csqlite_status csqlite_query_set(csqlite_query *q,
                                 const char *column,
                                 csqlite_value val)
{
    csqlite_status st = CSQLITE_OK;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_INSERT && q->kind != CSQLITE_QUERY_UPDATE) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    /* Reject invalid or duplicate columns before pushing any parameter. */
    if (!csqlite_ident_is_valid(column) || has_assignment(q, column)) {
        return csqlite_query_fail(q, CSQLITE_ERR_INVALID_ARG);
    }

    st = csqlite_param_list_push(&q->set_params, val);
    if (st != CSQLITE_OK) {
        return csqlite_query_fail(q, st);
    }

    if (q->kind == CSQLITE_QUERY_INSERT) {
        st = append_insert_assignment(q, column);
    } else {
        st = append_update_assignment(q, column);
    }

    if (st != CSQLITE_OK) {
        return csqlite_query_fail(q, st);
    }

    q->sql_dirty = true;
    return CSQLITE_OK;
}

csqlite_status csqlite_query_allow_unfiltered(csqlite_query *q)
{
    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_UPDATE && q->kind != CSQLITE_QUERY_DELETE) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    q->allow_unfiltered = true;
    q->sql_dirty = true;
    return CSQLITE_OK;
}

csqlite_status csqlite_query_build_insert_sql(csqlite_query *q)
{
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;

    if (csqlite_sql_buf_len(&q->cols_buf) == 0U) {
        return CSQLITE_ERR_STATE;
    }

    csqlite_sql_buf_init(&tmp);
    st = csqlite_sql_buf_append(&tmp, "INSERT INTO ");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->table_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, " (");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->cols_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, ") VALUES (");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->values_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append_char(&tmp, ')');
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    csqlite_sql_buf_destroy(&q->built_sql);
    q->built_sql = tmp;
    q->sql_dirty = false;
    return CSQLITE_OK;

cleanup:
    csqlite_sql_buf_destroy(&tmp);
    return st;
}

csqlite_status csqlite_query_build_update_sql(csqlite_query *q)
{
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;
    bool has_where = csqlite_sql_buf_len(&q->where_buf) > 0U;

    if (csqlite_sql_buf_len(&q->set_buf) == 0U) {
        return CSQLITE_ERR_STATE;
    }
    if (!has_where && !q->allow_unfiltered) {
        return CSQLITE_ERR_STATE;
    }

    csqlite_sql_buf_init(&tmp);
    st = csqlite_sql_buf_append(&tmp, "UPDATE ");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->table_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, " SET ");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->set_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    if (has_where) {
        st = csqlite_sql_buf_append(&tmp, " WHERE ");
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
        st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->where_buf));
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    csqlite_sql_buf_destroy(&q->built_sql);
    q->built_sql = tmp;
    q->sql_dirty = false;
    return CSQLITE_OK;

cleanup:
    csqlite_sql_buf_destroy(&tmp);
    return st;
}

csqlite_status csqlite_query_build_delete_sql(csqlite_query *q)
{
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;
    bool has_where = csqlite_sql_buf_len(&q->where_buf) > 0U;

    if (!has_where && !q->allow_unfiltered) {
        return CSQLITE_ERR_STATE;
    }

    csqlite_sql_buf_init(&tmp);
    st = csqlite_sql_buf_append(&tmp, "DELETE FROM ");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }
    st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->table_buf));
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    if (has_where) {
        st = csqlite_sql_buf_append(&tmp, " WHERE ");
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
        st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->where_buf));
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    csqlite_sql_buf_destroy(&q->built_sql);
    q->built_sql = tmp;
    q->sql_dirty = false;
    return CSQLITE_OK;

cleanup:
    csqlite_sql_buf_destroy(&tmp);
    return st;
}

static csqlite_status push_all_params(csqlite_param_list *dst,
                                      const csqlite_param_list *src)
{
    size_t i = 0;
    size_t n = csqlite_param_list_count(src);
    csqlite_status st = CSQLITE_OK;

    for (i = 0; i < n; i++) {
        st = csqlite_param_list_push(dst, *csqlite_param_list_get(src, i));
        if (st != CSQLITE_OK) {
            return st;
        }
    }

    return CSQLITE_OK;
}

static csqlite_status exec_update_query(csqlite_conn *conn,
                                        const char *sql,
                                        const csqlite_query *q)
{
    csqlite_param_list combined;
    csqlite_status st = CSQLITE_OK;

    /*
     * Bind SET parameters first and WHERE parameters second, matching the
     * canonical `UPDATE ... SET ... WHERE ...` placeholder order regardless of
     * whether the caller invoked where() or set() first.
     */
    csqlite_param_list_init(&combined);
    st = push_all_params(&combined, &q->set_params);
    if (st == CSQLITE_OK) {
        st = push_all_params(&combined, &q->where_params);
    }
    if (st == CSQLITE_OK) {
        st = csqlite_stmt_exec(conn, sql, &combined);
    }

    csqlite_param_list_destroy(&combined);
    return st;
}

csqlite_status csqlite_query_exec_on(csqlite_conn *conn, csqlite_query *q)
{
    const char *sql = NULL;

    if (conn == NULL || q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind == CSQLITE_QUERY_SELECT) {
        return CSQLITE_ERR_STATE;
    }

    sql = csqlite_query_sql(q);
    if (sql == NULL) {
        return q->status != CSQLITE_OK ? q->status : CSQLITE_ERR_STATE;
    }

    switch (q->kind) {
    case CSQLITE_QUERY_INSERT:
        return csqlite_stmt_exec(conn, sql, &q->set_params);
    case CSQLITE_QUERY_UPDATE:
        return exec_update_query(conn, sql, q);
    case CSQLITE_QUERY_DELETE:
        return csqlite_stmt_exec(conn, sql, &q->where_params);
    default:
        return CSQLITE_ERR_INTERNAL;
    }
}

csqlite_status csqlite_query_exec(csqlite_query *q)
{
    csqlite_conn *conn = NULL;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (q->status != CSQLITE_OK) {
        return q->status;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_query_exec_on(conn, q);
}
