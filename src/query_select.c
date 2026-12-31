#include "query_internal.h"

#include <stdio.h>
#include <stdlib.h>

struct csqlite_row {
    sqlite3_stmt *stmt;
};

typedef struct query_row_adapter_ctx {
    csqlite_query_row_cb on_row;
    void *user_ctx;
} query_row_adapter_ctx;

csqlite_status csqlite_query_fail(csqlite_query *q, csqlite_status st)
{
    if (q != NULL && q->status == CSQLITE_OK) {
        q->status = st;
    }
    return st;
}

static bool op_needs_param(csqlite_op op)
{
    return op != CSQLITE_OP_IS_NULL && op != CSQLITE_OP_IS_NOT_NULL;
}

static const char *op_to_sql(csqlite_op op)
{
    switch (op) {
    case CSQLITE_OP_EQ:
        return " = ?";
    case CSQLITE_OP_NEQ:
        return " != ?";
    case CSQLITE_OP_LT:
        return " < ?";
    case CSQLITE_OP_LTE:
        return " <= ?";
    case CSQLITE_OP_GT:
        return " > ?";
    case CSQLITE_OP_GTE:
        return " >= ?";
    case CSQLITE_OP_LIKE:
        return " LIKE ?";
    case CSQLITE_OP_IS_NULL:
        return " IS NULL";
    case CSQLITE_OP_IS_NOT_NULL:
        return " IS NOT NULL";
    default:
        return NULL;
    }
}

static csqlite_status append_from_and_where(const csqlite_query *q,
                                            csqlite_sql_buf *out)
{
    csqlite_status st = CSQLITE_OK;

    st = csqlite_sql_buf_append(out, " FROM ");
    if (st != CSQLITE_OK) {
        return st;
    }

    st = csqlite_sql_buf_append(out, csqlite_sql_buf_str(&q->table_buf));
    if (st != CSQLITE_OK) {
        return st;
    }

    if (csqlite_sql_buf_len(&q->joins_buf) > 0U) {
        st = csqlite_sql_buf_append(out, csqlite_sql_buf_str(&q->joins_buf));
        if (st != CSQLITE_OK) {
            return st;
        }
    }

    if (csqlite_sql_buf_len(&q->where_buf) > 0U) {
        st = csqlite_sql_buf_append(out, " WHERE ");
        if (st != CSQLITE_OK) {
            return st;
        }
        st = csqlite_sql_buf_append(out, csqlite_sql_buf_str(&q->where_buf));
        if (st != CSQLITE_OK) {
            return st;
        }
    }

    return CSQLITE_OK;
}

static csqlite_status append_limit_offset(const csqlite_query *q,
                                          csqlite_sql_buf *out)
{
    char num_buf[32];
    csqlite_status st = CSQLITE_OK;

    if (q->has_limit) {
        (void)snprintf(num_buf, sizeof(num_buf), " LIMIT %lld",
                       (long long)q->limit_val);
        st = csqlite_sql_buf_append(out, num_buf);
        if (st != CSQLITE_OK) {
            return st;
        }
    } else if (q->has_offset) {
        /* SQLite requires a LIMIT clause whenever OFFSET is present. */
        st = csqlite_sql_buf_append(out, " LIMIT -1");
        if (st != CSQLITE_OK) {
            return st;
        }
    }

    if (q->has_offset) {
        (void)snprintf(num_buf, sizeof(num_buf), " OFFSET %lld",
                       (long long)q->offset_val);
        st = csqlite_sql_buf_append(out, num_buf);
        if (st != CSQLITE_OK) {
            return st;
        }
    }

    return CSQLITE_OK;
}

static csqlite_status build_select_sql(csqlite_query *q)
{
    csqlite_sql_buf tmp;
    const char *cols = NULL;
    csqlite_status st = CSQLITE_OK;

    csqlite_sql_buf_init(&tmp);

    st = csqlite_sql_buf_append(&tmp, "SELECT ");
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    cols = (csqlite_sql_buf_len(&q->cols_buf) > 0U)
               ? csqlite_sql_buf_str(&q->cols_buf)
               : "*";
    st = csqlite_sql_buf_append(&tmp, cols);
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = append_from_and_where(q, &tmp);
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    if (csqlite_sql_buf_len(&q->order_buf) > 0U) {
        st = csqlite_sql_buf_append(&tmp, " ORDER BY ");
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
        st = csqlite_sql_buf_append(&tmp, csqlite_sql_buf_str(&q->order_buf));
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    st = append_limit_offset(q, &tmp);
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

static csqlite_status query_add_where(csqlite_query *q,
                                      bool is_or,
                                      const char *column,
                                      csqlite_op op,
                                      csqlite_value val)
{
    const char *op_sql = NULL;
    csqlite_sql_buf col_tmp;
    csqlite_sql_buf pred_tmp;
    csqlite_status st = CSQLITE_OK;
    bool has_existing = false;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind == CSQLITE_QUERY_INSERT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    op_sql = op_to_sql(op);
    if (op_sql == NULL) {
        return csqlite_query_fail(q, CSQLITE_ERR_INVALID_ARG);
    }

    has_existing = csqlite_sql_buf_len(&q->where_buf) > 0U;
    if (is_or && !has_existing) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    csqlite_sql_buf_init(&col_tmp);
    csqlite_sql_buf_init(&pred_tmp);

    /* Validate and quote identifier before touching where_params or where_buf. */
    st = csqlite_sql_buf_append_qualified_ident(&col_tmp, column);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    if (has_existing) {
        st = csqlite_sql_buf_append(&pred_tmp, is_or ? " OR " : " AND ");
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    st = csqlite_sql_buf_append(&pred_tmp, csqlite_sql_buf_str(&col_tmp));
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append(&pred_tmp, op_sql);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    if (op_needs_param(op)) {
        st = csqlite_param_list_push(&q->where_params, val);
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    st = csqlite_sql_buf_append(&q->where_buf, csqlite_sql_buf_str(&pred_tmp));
    if (st != CSQLITE_OK) {
        goto fail;
    }

    csqlite_sql_buf_destroy(&col_tmp);
    csqlite_sql_buf_destroy(&pred_tmp);
    q->sql_dirty = true;
    return CSQLITE_OK;

fail:
    csqlite_sql_buf_destroy(&col_tmp);
    csqlite_sql_buf_destroy(&pred_tmp);
    return csqlite_query_fail(q, st);
}

static csqlite_status query_row_adapter(sqlite3_stmt *stmt, void *ctx)
{
    query_row_adapter_ctx *adapter = (query_row_adapter_ctx *)ctx;
    struct csqlite_row row;

    row.stmt = stmt;
    return adapter->on_row(&row, adapter->user_ctx);
}

static csqlite_status on_count_row(sqlite3_stmt *stmt, void *ctx)
{
    int64_t *out_count = (int64_t *)ctx;
    *out_count = (int64_t)sqlite3_column_int64(stmt, 0);
    return CSQLITE_OK;
}

static bool row_col_valid(const csqlite_row *row, int col)
{
    return row != NULL && row->stmt != NULL &&
           col >= 0 && col < sqlite3_column_count(row->stmt);
}

csqlite_query *csqlite_query_alloc(csqlite_query_kind kind, const char *table)
{
    csqlite_query *q = NULL;

    if (!csqlite_ident_is_valid(table)) {
        return NULL;
    }

    q = (csqlite_query *)calloc(1, sizeof(*q));
    if (q == NULL) {
        return NULL;
    }

    q->kind = kind;
    csqlite_sql_buf_init(&q->table_buf);
    csqlite_sql_buf_init(&q->cols_buf);
    csqlite_sql_buf_init(&q->values_buf);
    csqlite_sql_buf_init(&q->set_buf);
    csqlite_sql_buf_init(&q->joins_buf);
    csqlite_sql_buf_init(&q->where_buf);
    csqlite_sql_buf_init(&q->order_buf);
    csqlite_sql_buf_init(&q->built_sql);
    csqlite_param_list_init(&q->set_params);
    csqlite_param_list_init(&q->where_params);
    q->sql_dirty = true;
    q->status = CSQLITE_OK;

    if (csqlite_sql_buf_append_ident(&q->table_buf, table) != CSQLITE_OK) {
        csqlite_query_free(q);
        return NULL;
    }

    return q;
}

csqlite_query *csqlite_query_select(const char *table)
{
    return csqlite_query_alloc(CSQLITE_QUERY_SELECT, table);
}

void csqlite_query_free(csqlite_query *q)
{
    if (q == NULL) {
        return;
    }

    csqlite_sql_buf_destroy(&q->table_buf);
    csqlite_sql_buf_destroy(&q->cols_buf);
    csqlite_sql_buf_destroy(&q->values_buf);
    csqlite_sql_buf_destroy(&q->set_buf);
    csqlite_sql_buf_destroy(&q->joins_buf);
    csqlite_sql_buf_destroy(&q->where_buf);
    csqlite_sql_buf_destroy(&q->order_buf);
    csqlite_sql_buf_destroy(&q->built_sql);
    csqlite_param_list_destroy(&q->set_params);
    csqlite_param_list_destroy(&q->where_params);
    free(q);
}

csqlite_status csqlite_query_status(const csqlite_query *q)
{
    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    return q->status;
}

csqlite_status csqlite_query_column(csqlite_query *q, const char *column)
{
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    csqlite_sql_buf_init(&tmp);
    if (csqlite_sql_buf_len(&q->cols_buf) > 0U) {
        st = csqlite_sql_buf_append(&tmp, ", ");
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    st = csqlite_sql_buf_append_qualified_ident(&tmp, column);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append(&q->cols_buf, csqlite_sql_buf_str(&tmp));
    if (st != CSQLITE_OK) {
        goto fail;
    }

    csqlite_sql_buf_destroy(&tmp);
    q->sql_dirty = true;
    return CSQLITE_OK;

fail:
    csqlite_sql_buf_destroy(&tmp);
    return csqlite_query_fail(q, st);
}

csqlite_status csqlite_query_join(csqlite_query *q,
                                  csqlite_join_type type,
                                  const char *table,
                                  const char *left_col,
                                  const char *right_col)
{
    const char *kw = NULL;
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    if (type == CSQLITE_JOIN_INNER) {
        kw = " INNER JOIN ";
    } else if (type == CSQLITE_JOIN_LEFT) {
        kw = " LEFT JOIN ";
    } else {
        return csqlite_query_fail(q, CSQLITE_ERR_INVALID_ARG);
    }

    /* Assemble full JOIN clause in `tmp` so invalid args never mutate `joins_buf`. */
    csqlite_sql_buf_init(&tmp);
    st = csqlite_sql_buf_append(&tmp, kw);
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append_ident(&tmp, table);
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append(&tmp, " ON ");
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append_qualified_ident(&tmp, left_col);
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append(&tmp, " = ");
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append_qualified_ident(&tmp, right_col);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append(&q->joins_buf, csqlite_sql_buf_str(&tmp));
    if (st != CSQLITE_OK) {
        goto fail;
    }

    csqlite_sql_buf_destroy(&tmp);
    q->sql_dirty = true;
    return CSQLITE_OK;

fail:
    csqlite_sql_buf_destroy(&tmp);
    return csqlite_query_fail(q, st);
}

csqlite_status csqlite_query_where(csqlite_query *q,
                                   const char *column,
                                   csqlite_op op,
                                   csqlite_value val)
{
    return query_add_where(q, false, column, op, val);
}

csqlite_status csqlite_query_and_where(csqlite_query *q,
                                       const char *column,
                                       csqlite_op op,
                                       csqlite_value val)
{
    return query_add_where(q, false, column, op, val);
}

csqlite_status csqlite_query_or_where(csqlite_query *q,
                                      const char *column,
                                      csqlite_op op,
                                      csqlite_value val)
{
    return query_add_where(q, true, column, op, val);
}

csqlite_status csqlite_where_eq(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_EQ, val);
}

csqlite_status csqlite_where_neq(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_NEQ, val);
}

csqlite_status csqlite_where_lt(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_LT, val);
}

csqlite_status csqlite_where_lte(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_LTE, val);
}

csqlite_status csqlite_where_gt(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_GT, val);
}

csqlite_status csqlite_where_gte(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_GTE, val);
}

csqlite_status csqlite_where_like(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_where(q, column, CSQLITE_OP_LIKE, val);
}

csqlite_status csqlite_where_is_null(csqlite_query *q, const char *column)
{
    return csqlite_query_where(q, column, CSQLITE_OP_IS_NULL, csqlite_null());
}

csqlite_status csqlite_where_is_not_null(csqlite_query *q, const char *column)
{
    return csqlite_query_where(q, column, CSQLITE_OP_IS_NOT_NULL, csqlite_null());
}

csqlite_status csqlite_and_where_like(csqlite_query *q, const char *column, csqlite_value val)
{
    return csqlite_query_and_where(q, column, CSQLITE_OP_LIKE, val);
}

csqlite_status csqlite_order_by(csqlite_query *q,
                                const char *column,
                                csqlite_sort_dir dir)
{
    const char *dir_sql = NULL;
    csqlite_sql_buf tmp;
    csqlite_status st = CSQLITE_OK;

    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }

    if (dir == CSQLITE_ASC) {
        dir_sql = " ASC";
    } else if (dir == CSQLITE_DESC) {
        dir_sql = " DESC";
    } else {
        return csqlite_query_fail(q, CSQLITE_ERR_INVALID_ARG);
    }

    csqlite_sql_buf_init(&tmp);
    if (csqlite_sql_buf_len(&q->order_buf) > 0U) {
        st = csqlite_sql_buf_append(&tmp, ", ");
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    st = csqlite_sql_buf_append_qualified_ident(&tmp, column);
    if (st != CSQLITE_OK) {
        goto fail;
    }
    st = csqlite_sql_buf_append(&tmp, dir_sql);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append(&q->order_buf, csqlite_sql_buf_str(&tmp));
    if (st != CSQLITE_OK) {
        goto fail;
    }

    csqlite_sql_buf_destroy(&tmp);
    q->sql_dirty = true;
    return CSQLITE_OK;

fail:
    csqlite_sql_buf_destroy(&tmp);
    return csqlite_query_fail(q, st);
}

csqlite_status csqlite_limit(csqlite_query *q, int64_t limit)
{
    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }
    if (limit < 0) {
        return csqlite_query_fail(q, CSQLITE_ERR_RANGE);
    }

    q->has_limit = true;
    q->limit_val = limit;
    q->sql_dirty = true;
    return CSQLITE_OK;
}

csqlite_status csqlite_offset(csqlite_query *q, int64_t offset)
{
    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return csqlite_query_fail(q, CSQLITE_ERR_STATE);
    }
    if (offset < 0) {
        return csqlite_query_fail(q, CSQLITE_ERR_RANGE);
    }

    q->has_offset = true;
    q->offset_val = offset;
    q->sql_dirty = true;
    return CSQLITE_OK;
}

const char *csqlite_query_sql(csqlite_query *q)
{
    csqlite_status st = CSQLITE_OK;

    if (q == NULL || q->status != CSQLITE_OK) {
        return NULL;
    }

    if (q->sql_dirty) {
        switch (q->kind) {
        case CSQLITE_QUERY_SELECT:
            st = build_select_sql(q);
            break;
        case CSQLITE_QUERY_INSERT:
            st = csqlite_query_build_insert_sql(q);
            break;
        case CSQLITE_QUERY_UPDATE:
            st = csqlite_query_build_update_sql(q);
            break;
        case CSQLITE_QUERY_DELETE:
            st = csqlite_query_build_delete_sql(q);
            break;
        default:
            st = CSQLITE_ERR_INTERNAL;
            break;
        }

        if (st != CSQLITE_OK) {
            /* Incomplete write queries return NULL without poisoning q->status. */
            if (st != CSQLITE_ERR_STATE) {
                (void)csqlite_query_fail(q, st);
            }
            return NULL;
        }
    }

    return csqlite_sql_buf_str(&q->built_sql);
}

size_t csqlite_query_param_count(const csqlite_query *q)
{
    if (q == NULL) {
        return 0;
    }

    return csqlite_param_list_count(&q->set_params) +
           csqlite_param_list_count(&q->where_params);
}

csqlite_status csqlite_query_each_on(csqlite_conn *conn,
                                     csqlite_query *q,
                                     csqlite_query_row_cb on_row,
                                     void *ctx)
{
    const char *sql = NULL;
    query_row_adapter_ctx adapter;

    if (conn == NULL || q == NULL || on_row == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return CSQLITE_ERR_STATE;
    }

    sql = csqlite_query_sql(q);
    if (sql == NULL) {
        return q->status != CSQLITE_OK ? q->status : CSQLITE_ERR_INTERNAL;
    }

    adapter.on_row = on_row;
    adapter.user_ctx = ctx;
    return csqlite_stmt_query(conn, sql, &q->where_params,
                              query_row_adapter, &adapter);
}

csqlite_status csqlite_query_each(csqlite_query *q,
                                  csqlite_query_row_cb on_row,
                                  void *ctx)
{
    csqlite_conn *conn = NULL;

    if (q == NULL || on_row == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (q->status != CSQLITE_OK) {
        return q->status;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_query_each_on(conn, q, on_row, ctx);
}

csqlite_status csqlite_count_on(csqlite_conn *conn,
                                csqlite_query *q,
                                int64_t *out_count)
{
    csqlite_sql_buf count_sql;
    csqlite_status st = CSQLITE_OK;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (conn == NULL || q == NULL || out_count == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT) {
        return CSQLITE_ERR_STATE;
    }

    csqlite_sql_buf_init(&count_sql);
    st = csqlite_sql_buf_append(&count_sql, "SELECT COUNT(*)");
    if (st == CSQLITE_OK) {
        st = append_from_and_where(q, &count_sql);
    }
    if (st != CSQLITE_OK) {
        csqlite_sql_buf_destroy(&count_sql);
        return st;
    }

    st = csqlite_stmt_query(conn, csqlite_sql_buf_str(&count_sql),
                            &q->where_params, on_count_row, out_count);
    csqlite_sql_buf_destroy(&count_sql);
    return st;
}

csqlite_status csqlite_count(csqlite_query *q, int64_t *out_count)
{
    csqlite_conn *conn = NULL;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (q == NULL || out_count == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (q->status != CSQLITE_OK) {
        return q->status;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_count_on(conn, q, out_count);
}

int csqlite_row_col_count(const csqlite_row *row)
{
    if (row == NULL || row->stmt == NULL) {
        return 0;
    }

    return sqlite3_column_count(row->stmt);
}

const char *csqlite_row_col_name(const csqlite_row *row, int col)
{
    if (!row_col_valid(row, col)) {
        return NULL;
    }

    return sqlite3_column_name(row->stmt, col);
}

int csqlite_row_storage_class(const csqlite_row *row, int col)
{
    return row_col_valid(row, col) ? sqlite3_column_type(row->stmt, col) : SQLITE_NULL;
}

bool csqlite_row_is_null(const csqlite_row *row, int col)
{
    if (!row_col_valid(row, col)) {
        return true;
    }

    return sqlite3_column_type(row->stmt, col) == SQLITE_NULL;
}

int64_t csqlite_row_int(const csqlite_row *row, int col)
{
    if (!row_col_valid(row, col) || csqlite_row_is_null(row, col)) {
        return 0;
    }

    return (int64_t)sqlite3_column_int64(row->stmt, col);
}

double csqlite_row_real(const csqlite_row *row, int col)
{
    if (!row_col_valid(row, col) || csqlite_row_is_null(row, col)) {
        return 0.0;
    }

    return sqlite3_column_double(row->stmt, col);
}

const char *csqlite_row_text(const csqlite_row *row, int col)
{
    if (!row_col_valid(row, col) || csqlite_row_is_null(row, col)) {
        return NULL;
    }

    return (const char *)sqlite3_column_text(row->stmt, col);
}

size_t csqlite_row_text_bytes(const csqlite_row *row, int col)
{
    return (size_t)sqlite3_column_bytes(row->stmt, col);
}

const void *csqlite_row_blob(const csqlite_row *row, int col, size_t *out_size)
{
    int nbytes = 0;

    if (out_size != NULL) {
        *out_size = 0;
    }

    if (!row_col_valid(row, col) || csqlite_row_is_null(row, col)) {
        return NULL;
    }

    nbytes = sqlite3_column_bytes(row->stmt, col);
    if (nbytes <= 0) {
        /* Distinguish an empty non-NULL BLOB from SQL NULL using a valid sentinel. */
        return "";
    }

    if (out_size != NULL) {
        *out_size = (size_t)nbytes;
    }
    return sqlite3_column_blob(row->stmt, col);
}
