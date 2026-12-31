#include "csqlite/orm.h"

#include <float.h>
#include <limits.h>
#include <string.h>

#include "query_internal.h"
#include "sql_buf.h"

/* Callback state used when mapping rows from csqlite_query_each_on() into structs. */
typedef struct orm_fetch_ctx {
    const csqlite_model *model;
    unsigned char *out_bytes;
    size_t max_items;
    size_t count;
    bool capped;
} orm_fetch_ctx;

/* Reads an integer primary key argument and enforces 32-bit bounds when needed. */
static csqlite_status validate_int_pk_id(const csqlite_column *pk, int64_t id)
{
    if (pk == NULL || pk->type != CSQLITE_COL_INT) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (pk->size == sizeof(int32_t) &&
        (id < (int64_t)INT32_MIN || id > (int64_t)INT32_MAX)) {
        return CSQLITE_ERR_RANGE;
    }

    return CSQLITE_OK;
}

/* Reads a struct field via memcpy so arbitrary offsets remain strict-aliasing and alignment safe. */
static csqlite_status read_entity_col(const void *entity,
                                      const csqlite_column *col,
                                      csqlite_value *out_val)
{
    const unsigned char *base = (const unsigned char *)entity;
    const unsigned char *field_ptr = base + col->offset;

    if (col->null_offset != CSQLITE_NO_OFFSET) {
        bool is_null = false;
        memcpy(&is_null, base + col->null_offset, sizeof(is_null));
        if (is_null) {
            *out_val = csqlite_null();
            return CSQLITE_OK;
        }
    }

    switch (col->type) {
    case CSQLITE_COL_INT:
        if (col->size == sizeof(int32_t)) {
            int32_t v = 0;
            memcpy(&v, field_ptr, sizeof(v));
            *out_val = csqlite_int((int64_t)v);
            return CSQLITE_OK;
        }
        if (col->size == sizeof(int64_t)) {
            int64_t v = 0;
            memcpy(&v, field_ptr, sizeof(v));
            *out_val = csqlite_int(v);
            return CSQLITE_OK;
        }
        return CSQLITE_ERR_INVALID_ARG;

    case CSQLITE_COL_REAL:
        if (col->size == sizeof(float)) {
            float v = 0.0f;
            memcpy(&v, field_ptr, sizeof(v));
            *out_val = csqlite_real((double)v);
            return CSQLITE_OK;
        }
        if (col->size == sizeof(double)) {
            double v = 0.0;
            memcpy(&v, field_ptr, sizeof(v));
            *out_val = csqlite_real(v);
            return CSQLITE_OK;
        }
        return CSQLITE_ERR_INVALID_ARG;

    case CSQLITE_COL_TEXT:
        if (memchr(field_ptr, '\0', col->size) == NULL) {
            return CSQLITE_ERR_INVALID_ARG;
        }
        *out_val = csqlite_text((const char *)field_ptr);
        return CSQLITE_OK;

    case CSQLITE_COL_BLOB:
        *out_val = csqlite_blob(field_ptr, col->size);
        return CSQLITE_OK;

    default:
        return CSQLITE_ERR_INVALID_ARG;
    }
}

/* Maps a single SQLite row into a zero-initialized struct slot using memcpy. */
static csqlite_status write_row_to_entity(const csqlite_row *row,
                                          const csqlite_model *model,
                                          void *slot)
{
    unsigned char *base = (unsigned char *)slot;
    size_t i = 0;

    memset(base, 0, model->struct_size);

    if (model->column_count > (size_t)INT_MAX ||
        csqlite_row_col_count(row) != (int)model->column_count) {
        return CSQLITE_ERR_STATE;
    }

    for (i = 0; i < model->column_count; i++) {
        const csqlite_column *col = &model->columns[i];
        unsigned char *field_ptr = base + col->offset;
        int col_idx = (int)i;

        if (csqlite_row_is_null(row, col_idx)) {
            if (col->null_offset != CSQLITE_NO_OFFSET) {
                bool is_null = true;
                memcpy(base + col->null_offset, &is_null, sizeof(is_null));
            } else if ((col->flags & (CSQLITE_COL_NOT_NULL | CSQLITE_COL_PRIMARY_KEY)) != 0U) {
                return CSQLITE_ERR_SQL;
            }
            continue;
        }

        if (col->null_offset != CSQLITE_NO_OFFSET) {
            bool is_null = false;
            memcpy(base + col->null_offset, &is_null, sizeof(is_null));
        }

        int storage = csqlite_row_storage_class(row, col_idx);
        if ((col->type == CSQLITE_COL_INT && storage != SQLITE_INTEGER) ||
            (col->type == CSQLITE_COL_REAL && storage != SQLITE_FLOAT) ||
            (col->type == CSQLITE_COL_TEXT && storage != SQLITE_TEXT) ||
            (col->type == CSQLITE_COL_BLOB && storage != SQLITE_BLOB)) {
            return CSQLITE_ERR_SQL;
        }

        switch (col->type) {
        case CSQLITE_COL_INT: {
            int64_t v = csqlite_row_int(row, col_idx);
            if (col->size == sizeof(int32_t)) {
                int32_t narrowed = 0;
                if (v < (int64_t)INT32_MIN || v > (int64_t)INT32_MAX) {
                    return CSQLITE_ERR_RANGE;
                }
                narrowed = (int32_t)v;
                memcpy(field_ptr, &narrowed, sizeof(narrowed));
            } else if (col->size == sizeof(int64_t)) {
                memcpy(field_ptr, &v, sizeof(v));
            } else {
                return CSQLITE_ERR_INVALID_ARG;
            }
            break;
        }

        case CSQLITE_COL_REAL: {
            double v = csqlite_row_real(row, col_idx);
            if (col->size == sizeof(float)) {
                if (v < -FLT_MAX || v > FLT_MAX) {
                    return CSQLITE_ERR_RANGE;
                }
                float narrowed = (float)v;
                if ((col->flags & CSQLITE_COL_PRIMARY_KEY) != 0U && (double)narrowed != v) {
                    return CSQLITE_ERR_RANGE;
                }
                memcpy(field_ptr, &narrowed, sizeof(narrowed));
            } else if (col->size == sizeof(double)) {
                memcpy(field_ptr, &v, sizeof(v));
            } else {
                return CSQLITE_ERR_INVALID_ARG;
            }
            break;
        }

        case CSQLITE_COL_TEXT: {
            const char *txt = csqlite_row_text(row, col_idx);
            size_t len = 0;
            if (txt == NULL) {
                return CSQLITE_ERR_SQL;
            }
            len = csqlite_row_text_bytes(row, col_idx);
            if (len >= col->size || memchr(txt, '\0', len) != NULL) {
                return CSQLITE_ERR_RANGE;
            }
            memcpy(field_ptr, txt, len + 1U);
            break;
        }

        case CSQLITE_COL_BLOB: {
            size_t blob_len = 0;
            const void *blob_data = csqlite_row_blob(row, col_idx, &blob_len);
            if (blob_data == NULL) {
                return CSQLITE_ERR_SQL;
            }
            if (blob_len > col->size ||
                ((col->flags & CSQLITE_COL_PRIMARY_KEY) != 0U && blob_len != col->size)) {
                return CSQLITE_ERR_RANGE;
            }
            if (blob_len > 0U) {
                memcpy(field_ptr, blob_data, blob_len);
            }
            break;
        }

        default:
            return CSQLITE_ERR_INVALID_ARG;
        }
    }

    return CSQLITE_OK;
}

static csqlite_status orm_fetch_row_cb(const csqlite_row *row, void *raw_ctx)
{
    orm_fetch_ctx *ctx = (orm_fetch_ctx *)raw_ctx;
    unsigned char *slot = NULL;
    csqlite_status st = CSQLITE_OK;

    slot = ctx->out_bytes + (ctx->count * ctx->model->struct_size);
    st = write_row_to_entity(row, ctx->model, slot);
    if (st != CSQLITE_OK) {
        return st;
    }

    ctx->count++;
    /* Stop before SQLite steps another row once the caller's array is full. */
    if (ctx->count == ctx->max_items) {
        ctx->capped = true;
        return CSQLITE_ERR_RANGE;
    }
    return CSQLITE_OK;
}

static csqlite_status orm_join_model(csqlite_query *q,
                                     csqlite_join_type type,
                                     const csqlite_model *target_model,
                                     const char *left_col,
                                     const char *right_col)
{
    if (q == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (csqlite_model_validate(target_model) != CSQLITE_OK) {
        return csqlite_query_fail(q, CSQLITE_ERR_INVALID_ARG);
    }

    return csqlite_query_join(q, type, target_model->table_name,
                              left_col, right_col);
}

csqlite_query *csqlite_from(const csqlite_model *model)
{
    csqlite_query *q = NULL;
    size_t i = 0;

    if (csqlite_model_validate(model) != CSQLITE_OK) {
        return NULL;
    }

    q = csqlite_query_alloc(CSQLITE_QUERY_SELECT, model->table_name);
    if (q == NULL) {
        return NULL;
    }

    q->model = model;

    /* Emit table-qualified projections so joined queries stay unambiguous. */
    for (i = 0; i < model->column_count; i++) {
        if (i > 0U && csqlite_sql_buf_append(&q->cols_buf, ", ") != CSQLITE_OK) {
            goto fail;
        }
        if (csqlite_sql_buf_append_ident(&q->cols_buf, model->table_name) != CSQLITE_OK ||
            csqlite_sql_buf_append_char(&q->cols_buf, '.') != CSQLITE_OK ||
            csqlite_sql_buf_append_ident(&q->cols_buf, model->columns[i].name) != CSQLITE_OK) {
            goto fail;
        }
    }

    q->sql_dirty = true;
    return q;

fail:
    csqlite_query_free(q);
    return NULL;
}

csqlite_status csqlite_join(csqlite_query *q,
                            const csqlite_model *target_model,
                            const char *left_col,
                            const char *right_col)
{
    return orm_join_model(q, CSQLITE_JOIN_INNER, target_model,
                          left_col, right_col);
}

csqlite_status csqlite_left_join(csqlite_query *q,
                                 const csqlite_model *target_model,
                                 const char *left_col,
                                 const char *right_col)
{
    return orm_join_model(q, CSQLITE_JOIN_LEFT, target_model,
                          left_col, right_col);
}

csqlite_status csqlite_fetch_all_on(csqlite_conn *conn,
                                    csqlite_query *q,
                                    void *out_array,
                                    size_t max_items,
                                    size_t *out_count)
{
    orm_fetch_ctx ctx;
    csqlite_status st = CSQLITE_OK;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (conn == NULL || q == NULL || out_count == NULL ||
        (max_items > 0U && out_array == NULL)) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT || q->model == NULL) {
        return CSQLITE_ERR_STATE;
    }
    if (max_items == 0U) {
        return CSQLITE_OK;
    }

    ctx.model = q->model;
    ctx.out_bytes = (unsigned char *)out_array;
    ctx.max_items = max_items;
    ctx.count = 0;
    ctx.capped = false;

    st = csqlite_query_each_on(conn, q, orm_fetch_row_cb, &ctx);
    if (ctx.capped) {
        *out_count = ctx.count;
        return CSQLITE_OK;
    }
    if (st != CSQLITE_OK) {
        *out_count = 0;
        return st;
    }

    *out_count = ctx.count;
    return CSQLITE_OK;
}

csqlite_status csqlite_fetch_all(csqlite_query *q,
                                 void *out_array,
                                 size_t max_items,
                                 size_t *out_count)
{
    csqlite_conn *conn = NULL;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (q == NULL || out_count == NULL ||
        (max_items > 0U && out_array == NULL)) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (q->status != CSQLITE_OK) {
        return q->status;
    }
    if (q->kind != CSQLITE_QUERY_SELECT || q->model == NULL) {
        return CSQLITE_ERR_STATE;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_fetch_all_on(conn, q, out_array, max_items, out_count);
}

csqlite_status csqlite_create_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 void *entity)
{
    const csqlite_column *pk = NULL;
    csqlite_query *q = NULL;
    bool auto_pk = false;
    size_t i = 0;
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL || entity == NULL ||
        csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    if (pk == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    auto_pk = (pk->flags & CSQLITE_COL_AUTOINCREMENT) != 0U;

    q = csqlite_query_insert(model->table_name);
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    if (auto_pk && model->column_count == 1U) {
        st = csqlite_query_set(q, pk->name, csqlite_null());
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    } else {
        for (i = 0; i < model->column_count; i++) {
            const csqlite_column *col = &model->columns[i];
            csqlite_value val;

            if (auto_pk && col == pk) {
                continue;
            }

            st = read_entity_col(entity, col, &val);
            if (st != CSQLITE_OK) {
                goto cleanup;
            }

            st = csqlite_query_set(q, col->name, val);
            if (st != CSQLITE_OK) {
                goto cleanup;
            }
        }
    }

    st = csqlite_query_exec_on(conn, q);
    if (st == CSQLITE_OK && csqlite_changes(conn) == 0) {
        st = CSQLITE_ERR_NOT_FOUND;
    }
    if (st == CSQLITE_OK && auto_pk) {
        int64_t new_id = csqlite_last_insert_rowid(conn);
        memcpy((unsigned char *)entity + pk->offset, &new_id, sizeof(new_id));
    }

cleanup:
    csqlite_query_free(q);
    return st;
}

csqlite_status csqlite_create(const csqlite_model *model, void *entity)
{
    csqlite_conn *conn = NULL;

    if (entity == NULL || csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_create_on(conn, model, entity);
}

csqlite_status csqlite_find_by_id_on(csqlite_conn *conn,
                                     const csqlite_model *model,
                                     int64_t id,
                                     void *out_entity,
                                     bool *out_found)
{
    const csqlite_column *pk = NULL;
    csqlite_query *q = NULL;
    size_t count = 0;
    csqlite_status st = CSQLITE_OK;

    if (out_found != NULL) {
        *out_found = false;
    }
    if (csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (out_entity != NULL) {
        memset(out_entity, 0, model->struct_size);
    }

    if (conn == NULL || out_entity == NULL || out_found == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    st = validate_int_pk_id(pk, id);
    if (st != CSQLITE_OK) {
        return st;
    }

    q = csqlite_from(model);
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    st = csqlite_where_eq(q, pk->name, csqlite_int(id));
    if (st == CSQLITE_OK) {
        st = csqlite_limit(q, 1);
    }
    if (st == CSQLITE_OK) {
        st = csqlite_fetch_all_on(conn, q, out_entity, 1U, &count);
    }

    csqlite_query_free(q);
    if (st == CSQLITE_OK) {
        *out_found = (count == 1U);
    } else {
        memset(out_entity, 0, model->struct_size);
    }
    return st;
}

csqlite_status csqlite_find_by_id(const csqlite_model *model,
                                  int64_t id,
                                  void *out_entity,
                                  bool *out_found)
{
    const csqlite_column *pk = NULL;
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    if (out_found != NULL) {
        *out_found = false;
    }
    if (csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (out_entity != NULL) {
        memset(out_entity, 0, model->struct_size);
    }

    if (out_entity == NULL || out_found == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    st = validate_int_pk_id(pk, id);
    if (st != CSQLITE_OK) {
        return st;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_find_by_id_on(conn, model, id, out_entity, out_found);
}

csqlite_status csqlite_find_all_on(csqlite_conn *conn,
                                   const csqlite_model *model,
                                   void *out_array,
                                   size_t max_items,
                                   size_t *out_count)
{
    const csqlite_column *pk = NULL;
    csqlite_query *q = NULL;
    csqlite_status st = CSQLITE_OK;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (conn == NULL || out_count == NULL ||
        (max_items > 0U && out_array == NULL) ||
        csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }
    if (max_items == 0U) {
        return CSQLITE_OK;
    }

    pk = csqlite_model_pk(model);
    if (pk == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    q = csqlite_from(model);
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    st = csqlite_order_by(q, pk->name, CSQLITE_ASC);
    if (st == CSQLITE_OK) {
        st = csqlite_fetch_all_on(conn, q, out_array, max_items, out_count);
    }

    csqlite_query_free(q);
    return st;
}

csqlite_status csqlite_find_all(const csqlite_model *model,
                                void *out_array,
                                size_t max_items,
                                size_t *out_count)
{
    csqlite_conn *conn = NULL;

    if (out_count != NULL) {
        *out_count = 0;
    }

    if (out_count == NULL || (max_items > 0U && out_array == NULL) ||
        csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_find_all_on(conn, model, out_array, max_items, out_count);
}

csqlite_status csqlite_update_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 const void *entity)
{
    const csqlite_column *pk = NULL;
    csqlite_query *q = NULL;
    csqlite_value pk_val;
    size_t i = 0;
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL || entity == NULL ||
        csqlite_model_validate(model) != CSQLITE_OK ||
        model->column_count < 2U) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    if (pk == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = read_entity_col(entity, pk, &pk_val);
    if (st != CSQLITE_OK) {
        return st;
    }

    q = csqlite_query_update(model->table_name);
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    for (i = 0; i < model->column_count; i++) {
        const csqlite_column *col = &model->columns[i];
        csqlite_value val;

        if (col == pk) {
            continue;
        }

        st = read_entity_col(entity, col, &val);
        if (st != CSQLITE_OK) {
            goto cleanup;
        }

        st = csqlite_query_set(q, col->name, val);
        if (st != CSQLITE_OK) {
            goto cleanup;
        }
    }

    st = csqlite_where_eq(q, pk->name, pk_val);
    if (st != CSQLITE_OK) {
        goto cleanup;
    }

    st = csqlite_query_exec_on(conn, q);
    if (st == CSQLITE_OK && csqlite_changes(conn) == 0) {
        st = CSQLITE_ERR_NOT_FOUND;
    }

cleanup:
    csqlite_query_free(q);
    return st;
}

csqlite_status csqlite_update(const csqlite_model *model, const void *entity)
{
    csqlite_conn *conn = NULL;

    if (entity == NULL || csqlite_model_validate(model) != CSQLITE_OK ||
        model->column_count < 2U) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_update_on(conn, model, entity);
}

csqlite_status csqlite_delete_by_id_on(csqlite_conn *conn,
                                       const csqlite_model *model,
                                       int64_t id)
{
    const csqlite_column *pk = NULL;
    csqlite_query *q = NULL;
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL || csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    st = validate_int_pk_id(pk, id);
    if (st != CSQLITE_OK) {
        return st;
    }

    q = csqlite_query_delete(model->table_name);
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    st = csqlite_where_eq(q, pk->name, csqlite_int(id));
    if (st == CSQLITE_OK) {
        st = csqlite_query_exec_on(conn, q);
    }
    if (st == CSQLITE_OK && csqlite_changes(conn) == 0) {
        st = CSQLITE_ERR_NOT_FOUND;
    }

    csqlite_query_free(q);
    return st;
}

csqlite_status csqlite_delete_by_id(const csqlite_model *model, int64_t id)
{
    const csqlite_column *pk = NULL;
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    if (csqlite_model_validate(model) != CSQLITE_OK) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    pk = csqlite_model_pk(model);
    st = validate_int_pk_id(pk, id);
    if (st != CSQLITE_OK) {
        return st;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_delete_by_id_on(conn, model, id);
}
