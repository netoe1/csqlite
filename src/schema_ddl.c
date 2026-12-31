#include "csqlite/schema.h"

#include <string.h>

#include "sql_buf.h"
#include "stmt.h"

static csqlite_status append_column_ddl(csqlite_sql_buf *ddl,
                                        const csqlite_column *col)
{
    const char *type_sql = csqlite_col_type_sql(col->type);
    csqlite_status st = CSQLITE_OK;

    if (type_sql == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = csqlite_sql_buf_append_ident(ddl, col->name);
    if (st != CSQLITE_OK) {
        return st;
    }

    st = csqlite_sql_buf_append_char(ddl, ' ');
    if (st == CSQLITE_OK) {
        st = csqlite_sql_buf_append(ddl, type_sql);
    }
    if (st == CSQLITE_OK && (col->flags & CSQLITE_COL_PRIMARY_KEY) != 0U) {
        st = csqlite_sql_buf_append(ddl, " PRIMARY KEY");
    }
    if (st == CSQLITE_OK && (col->flags & CSQLITE_COL_AUTOINCREMENT) != 0U) {
        st = csqlite_sql_buf_append(ddl, " AUTOINCREMENT");
    }
    if (st == CSQLITE_OK && (col->flags & (CSQLITE_COL_NOT_NULL | CSQLITE_COL_PRIMARY_KEY)) != 0U) {
        st = csqlite_sql_buf_append(ddl, " NOT NULL");
    }
    if (st == CSQLITE_OK && (col->flags & CSQLITE_COL_UNIQUE) != 0U) {
        st = csqlite_sql_buf_append(ddl, " UNIQUE");
    }

    if (st == CSQLITE_OK &&
        col->fk_table != NULL && col->fk_column != NULL) {
        st = csqlite_sql_buf_append(ddl, " REFERENCES ");
        if (st == CSQLITE_OK) {
            st = csqlite_sql_buf_append_ident(ddl, col->fk_table);
        }
        if (st == CSQLITE_OK) {
            st = csqlite_sql_buf_append_char(ddl, '(');
        }
        if (st == CSQLITE_OK) {
            st = csqlite_sql_buf_append_ident(ddl, col->fk_column);
        }
        if (st == CSQLITE_OK) {
            st = csqlite_sql_buf_append_char(ddl, ')');
        }
    }

    return st;
}

static csqlite_status build_create_table_sql(const csqlite_model *model,
                                             csqlite_sql_buf *out)
{
    size_t i = 0;
    csqlite_status st = CSQLITE_OK;

    csqlite_sql_buf_init(out);

    st = csqlite_model_validate(model);
    if (st != CSQLITE_OK) {
        return st;
    }

    st = csqlite_sql_buf_append(out, "CREATE TABLE IF NOT EXISTS ");
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append_ident(out, model->table_name);
    if (st != CSQLITE_OK) {
        goto fail;
    }

    st = csqlite_sql_buf_append(out, " (");
    if (st != CSQLITE_OK) {
        goto fail;
    }

    for (i = 0; i < model->column_count; i++) {
        if (i > 0U) {
            st = csqlite_sql_buf_append(out, ", ");
            if (st != CSQLITE_OK) {
                goto fail;
            }
        }
        st = append_column_ddl(out, &model->columns[i]);
        if (st != CSQLITE_OK) {
            goto fail;
        }
    }

    st = csqlite_sql_buf_append_char(out, ')');
    if (st != CSQLITE_OK) {
        goto fail;
    }

    return CSQLITE_OK;

fail:
    csqlite_sql_buf_destroy(out);
    return st;
}

csqlite_status csqlite_schema_create_sql(const csqlite_model *model,
                                         char *buf,
                                         size_t buf_size)
{
    csqlite_sql_buf ddl;
    csqlite_status st = CSQLITE_OK;
    size_t len = 0;

    if (buf != NULL && buf_size > 0U) {
        buf[0] = '\0';
    }

    if (buf == NULL || buf_size == 0U) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = build_create_table_sql(model, &ddl);
    if (st != CSQLITE_OK) {
        return st;
    }

    len = csqlite_sql_buf_len(&ddl);
    if (len + 1U > buf_size) {
        csqlite_sql_buf_destroy(&ddl);
        return CSQLITE_ERR_RANGE;
    }

    memcpy(buf, csqlite_sql_buf_str(&ddl), len + 1U);
    csqlite_sql_buf_destroy(&ddl);
    return CSQLITE_OK;
}

csqlite_status csqlite_sync_on(csqlite_conn *conn, const csqlite_model *model)
{
    csqlite_sql_buf ddl;
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = build_create_table_sql(model, &ddl);
    if (st != CSQLITE_OK) {
        return st;
    }

    st = csqlite_stmt_exec(conn, csqlite_sql_buf_str(&ddl), NULL);
    csqlite_sql_buf_destroy(&ddl);
    return st;
}

csqlite_status csqlite_sync(const csqlite_model *model)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    /* Validate model first so invalid descriptors fail even when disconnected. */
    st = csqlite_model_validate(model);
    if (st != CSQLITE_OK) {
        return st;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_sync_on(conn, model);
}

csqlite_status csqlite_drop_table_on(csqlite_conn *conn,
                                     const csqlite_model *model)
{
    csqlite_sql_buf ddl;
    csqlite_status st = CSQLITE_OK;

    if (conn == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    st = csqlite_model_validate(model);
    if (st != CSQLITE_OK) {
        return st;
    }

    csqlite_sql_buf_init(&ddl);
    st = csqlite_sql_buf_append(&ddl, "DROP TABLE IF EXISTS ");
    if (st == CSQLITE_OK) {
        st = csqlite_sql_buf_append_ident(&ddl, model->table_name);
    }
    if (st == CSQLITE_OK) {
        st = csqlite_stmt_exec(conn, csqlite_sql_buf_str(&ddl), NULL);
    }

    csqlite_sql_buf_destroy(&ddl);
    return st;
}

csqlite_status csqlite_drop_table(const csqlite_model *model)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_model_validate(model);
    if (st != CSQLITE_OK) {
        return st;
    }

    conn = csqlite_default_conn();
    if (conn == NULL) {
        return CSQLITE_ERR_STATE;
    }

    return csqlite_drop_table_on(conn, model);
}
