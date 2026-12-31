#ifndef CSQLITE_QUERY_INTERNAL_H
#define CSQLITE_QUERY_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "csqlite/query.h"
#include "csqlite/schema.h"
#include "sql_buf.h"
#include "stmt.h"

/* SQLite storage class of a valid row column. */
int csqlite_row_storage_class(const csqlite_row *row, int col);

/* UTF-8 payload length after a successful csqlite_row_text() on this column. */
size_t csqlite_row_text_bytes(const csqlite_row *row, int col);

/* Discriminator shared across SELECT, INSERT, UPDATE, and DELETE builders. */
typedef enum csqlite_query_kind {
    CSQLITE_QUERY_SELECT = 0,
    CSQLITE_QUERY_INSERT,
    CSQLITE_QUERY_UPDATE,
    CSQLITE_QUERY_DELETE
} csqlite_query_kind;

/*
 * Internal representation of csqlite_query.
 * Keeping `set_params` separate from `where_params` lets callers chain
 * where() and set() in any order while still binding "?" in SQL order.
 */
struct csqlite_query {
    csqlite_query_kind kind;
    const csqlite_model *model;     /* Non-NULL for queries built via csqlite_from() */
    csqlite_sql_buf table_buf;      /* Quoted base table, e.g. "users" */
    csqlite_sql_buf cols_buf;       /* SELECT projections or INSERT column list */
    csqlite_sql_buf values_buf;     /* INSERT placeholder list ("?, ?") */
    csqlite_sql_buf set_buf;        /* UPDATE assignments ("col" = ?) */
    csqlite_sql_buf joins_buf;      /* SELECT JOIN clauses */
    csqlite_sql_buf where_buf;      /* WHERE predicates without leading "WHERE " */
    csqlite_sql_buf order_buf;      /* SELECT ORDER BY terms */
    csqlite_sql_buf built_sql;      /* Cached assembled SQL */
    csqlite_param_list set_params;  /* Bound values for INSERT/UPDATE SET */
    csqlite_param_list where_params;/* Bound values for WHERE predicates */
    bool has_limit;
    bool has_offset;
    bool allow_unfiltered;
    bool sql_dirty;
    int64_t limit_val;
    int64_t offset_val;
    csqlite_status status;          /* Latches the first builder error */
};

/* Allocates and initializes a query builder of `kind` targeting `table`. */
csqlite_query *csqlite_query_alloc(csqlite_query_kind kind, const char *table);

/* Records `st` as the sticky builder status if still CSQLITE_OK and returns `st`. */
csqlite_status csqlite_query_fail(csqlite_query *q, csqlite_status st);

/* Internal SQL assembly helpers implemented in src/query_write.c. */
csqlite_status csqlite_query_build_insert_sql(csqlite_query *q);
csqlite_status csqlite_query_build_update_sql(csqlite_query *q);
csqlite_status csqlite_query_build_delete_sql(csqlite_query *q);

#endif /* CSQLITE_QUERY_INTERNAL_H */
