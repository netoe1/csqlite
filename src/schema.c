#include "csqlite/schema.h"

#include <string.h>

#include "sql_buf.h"

#define CSQLITE_ALL_COL_FLAGS                                               \
    (CSQLITE_COL_PRIMARY_KEY | CSQLITE_COL_AUTOINCREMENT |                  \
     CSQLITE_COL_NOT_NULL | CSQLITE_COL_UNIQUE)

static unsigned char ascii_lower(unsigned char ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return (unsigned char)(ch + ('a' - 'A'));
    }
    return ch;
}

/* Pure ISO C11 case-insensitive ASCII comparison (SQLite column names are CI). */
static bool col_names_equal_ci(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (ascii_lower((unsigned char)*a) != ascii_lower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }

    return *a == *b;
}

static bool field_fits_struct(size_t struct_size, size_t offset, size_t size)
{
    return offset <= struct_size && size <= struct_size - offset;
}

static bool col_type_and_size_valid(const csqlite_column *col)
{
    switch (col->type) {
    case CSQLITE_COL_INT:
        return col->size == sizeof(int32_t) || col->size == sizeof(int64_t);
    case CSQLITE_COL_REAL:
        return col->size == sizeof(float) || col->size == sizeof(double);
    case CSQLITE_COL_TEXT:
        /* Require space for at least 1 character plus NUL terminator. */
        return col->size >= 2U;
    case CSQLITE_COL_BLOB:
        return col->size >= 1U;
    default:
        return false;
    }
}

static bool col_fk_valid(const csqlite_column *col)
{
    if (col->fk_table == NULL && col->fk_column == NULL) {
        return true;
    }
    if (col->fk_table == NULL || col->fk_column == NULL) {
        return false;
    }

    return csqlite_ident_is_valid(col->fk_table) &&
           csqlite_ident_is_valid(col->fk_column);
}

static bool col_nullable_valid(const csqlite_model *model,
                               const csqlite_column *col)
{
    if (col->null_offset == CSQLITE_NO_OFFSET) {
        return true;
    }

    if ((col->flags & (CSQLITE_COL_PRIMARY_KEY | CSQLITE_COL_NOT_NULL)) != 0U) {
        return false;
    }

    return field_fits_struct(model->struct_size, col->null_offset, sizeof(bool));
}

/* Both ranges have already passed field_fits_struct, so their ends fit size_t. */
static bool overlaps_column(size_t offset, size_t size, const csqlite_column *other)
{
    if (offset < other->offset + other->size && other->offset < offset + size) {
        return true;
    }
    return other->null_offset != CSQLITE_NO_OFFSET &&
           offset < other->null_offset + sizeof(bool) && other->null_offset < offset + size;
}

static bool validate_column(const csqlite_model *model,
                            const csqlite_column *col,
                            size_t index,
                            size_t *pk_count)
{
    size_t prev = 0;

    if (!csqlite_ident_is_valid(col->name)) {
        return false;
    }

    if (!col_type_and_size_valid(col)) {
        return false;
    }

    if (!field_fits_struct(model->struct_size, col->offset, col->size)) {
        return false;
    }

    if ((col->flags & ~CSQLITE_ALL_COL_FLAGS) != 0U) {
        return false;
    }

    if ((col->flags & CSQLITE_COL_AUTOINCREMENT) != 0U) {
        /* SQLite AUTOINCREMENT requires an INTEGER PRIMARY KEY (64-bit in csqlite). */
        if ((col->flags & CSQLITE_COL_PRIMARY_KEY) == 0U ||
            col->type != CSQLITE_COL_INT ||
            col->size != sizeof(int64_t)) {
            return false;
        }
    }

    if ((col->flags & CSQLITE_COL_PRIMARY_KEY) != 0U) {
        (*pk_count)++;
    }

    if (!col_fk_valid(col) || !col_nullable_valid(model, col)) {
        return false;
    }

    if (col->null_offset != CSQLITE_NO_OFFSET &&
        col->null_offset < col->offset + col->size &&
        col->offset < col->null_offset + sizeof(bool)) {
        return false;
    }

    for (prev = 0; prev < index; prev++) {
        const csqlite_column *other = &model->columns[prev];
        if (col_names_equal_ci(other->name, col->name) ||
            overlaps_column(col->offset, col->size, other) ||
            (col->null_offset != CSQLITE_NO_OFFSET &&
             overlaps_column(col->null_offset, sizeof(bool), other))) {
            return false;
        }
    }

    return true;
}

csqlite_status csqlite_model_validate(const csqlite_model *model)
{
    size_t i = 0;
    size_t pk_count = 0;

    if (model == NULL || model->columns == NULL ||
        model->column_count == 0U || model->struct_size == 0U) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    if (!csqlite_ident_is_valid(model->table_name)) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    for (i = 0; i < model->column_count; i++) {
        if (!validate_column(model, &model->columns[i], i, &pk_count)) {
            return CSQLITE_ERR_INVALID_ARG;
        }
    }

    return (pk_count == 1U) ? CSQLITE_OK : CSQLITE_ERR_INVALID_ARG;
}

const csqlite_column *csqlite_model_pk(const csqlite_model *model)
{
    size_t i = 0;

    if (model == NULL || model->columns == NULL) {
        return NULL;
    }

    for (i = 0; i < model->column_count; i++) {
        if ((model->columns[i].flags & CSQLITE_COL_PRIMARY_KEY) != 0U) {
            return &model->columns[i];
        }
    }

    return NULL;
}

const csqlite_column *csqlite_model_find_col(const csqlite_model *model,
                                             const char *name)
{
    size_t i = 0;

    if (model == NULL || model->columns == NULL ||
        name == NULL || name[0] == '\0') {
        return NULL;
    }

    for (i = 0; i < model->column_count; i++) {
        const char *col_name = model->columns[i].name;
        if (col_name != NULL && strcmp(col_name, name) == 0) {
            return &model->columns[i];
        }
    }

    return NULL;
}

const char *csqlite_col_type_sql(csqlite_col_type type)
{
    switch (type) {
    case CSQLITE_COL_INT:
        return "INTEGER";
    case CSQLITE_COL_REAL:
        return "REAL";
    case CSQLITE_COL_TEXT:
        return "TEXT";
    case CSQLITE_COL_BLOB:
        return "BLOB";
    default:
        return NULL;
    }
}
