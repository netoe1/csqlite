#ifndef CSQLITE_SCHEMA_H
#define CSQLITE_SCHEMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"

/* Sentinel indicating a column has no explicit NULL-indicator bool field. */
#define CSQLITE_NO_OFFSET ((size_t)-1)

/* Supported SQLite storage classes for C struct field mapping. */
typedef enum csqlite_col_type {
    CSQLITE_COL_INT = 0, /* SQLite INTEGER (maps int32_t / int / int64_t) */
    CSQLITE_COL_REAL,    /* SQLite REAL (maps float / double) */
    CSQLITE_COL_TEXT,    /* SQLite TEXT (maps fixed char[N] buffer, N >= 2) */
    CSQLITE_COL_BLOB     /* SQLite BLOB (maps fixed byte array, N >= 1) */
} csqlite_col_type;

/* Column constraint bitmask flags. */
#define CSQLITE_COL_NONE          0U
#define CSQLITE_COL_PRIMARY_KEY   (1U << 0)
#define CSQLITE_COL_AUTOINCREMENT (1U << 1)
#define CSQLITE_COL_NOT_NULL      (1U << 2)
#define CSQLITE_COL_UNIQUE        (1U << 3)

/* Ergonomic shorthand flag aliases matching the declarative model syntax. */
#define CSQLITE_PRIMARY_KEY   CSQLITE_COL_PRIMARY_KEY
#define CSQLITE_AUTOINCREMENT CSQLITE_COL_AUTOINCREMENT
#define CSQLITE_NOT_NULL      CSQLITE_COL_NOT_NULL
#define CSQLITE_UNIQUE        CSQLITE_COL_UNIQUE

/*
 * Metadata descriptor mapping a single C struct field to a SQLite table column.
 * Prefer constructing entries via CSQLITE_PK, CSQLITE_INT, CSQLITE_TEXT, etc.
 */
typedef struct csqlite_column {
    const char *name;       /* SQL column name (valid ASCII SQL identifier) */
    csqlite_col_type type;  /* SQLite storage class */
    size_t offset;          /* Byte offset inside parent struct (offsetof) */
    size_t size;            /* Byte size of mapped struct field (sizeof) */
    uint32_t flags;         /* Bitmask of CSQLITE_COL_* constraint flags */
    const char *fk_table;   /* Optional referenced table name (NULL if none) */
    const char *fk_column;  /* Optional referenced column name (NULL if none) */
    size_t null_offset;     /* Optional bool is_null field offset, or CSQLITE_NO_OFFSET */
} csqlite_column;

/*
 * Declarative table descriptor binding a SQLite table name to a C struct layout.
 * Typically defined once with CSQLITE_MODEL(Struct, "table_name", ...).
 */
typedef struct csqlite_model {
    const char *table_name;        /* SQL table name (valid ASCII SQL identifier) */
    size_t struct_size;            /* sizeof(Struct) */
    const csqlite_column *columns; /* Caller-owned array of column descriptors */
    size_t column_count;           /* Number of entries in `columns` */
} csqlite_model;

/* Declares an int64_t PRIMARY KEY AUTOINCREMENT column. */
#define CSQLITE_PK(Struct, field) \
    { #field, CSQLITE_COL_INT, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), \
      CSQLITE_COL_PRIMARY_KEY | CSQLITE_COL_AUTOINCREMENT, \
      NULL, NULL, CSQLITE_NO_OFFSET }

/* Declares an integer column (int32_t / int / int64_t). */
#define CSQLITE_INT(Struct, field, col_flags) \
    { #field, CSQLITE_COL_INT, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      NULL, NULL, CSQLITE_NO_OFFSET }

/* Declares a floating-point column (float / double). */
#define CSQLITE_REAL(Struct, field, col_flags) \
    { #field, CSQLITE_COL_REAL, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      NULL, NULL, CSQLITE_NO_OFFSET }

/* Declares a fixed-size NUL-terminated text buffer column (char field[N], N >= 2). */
#define CSQLITE_TEXT(Struct, field, col_flags) \
    { #field, CSQLITE_COL_TEXT, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      NULL, NULL, CSQLITE_NO_OFFSET }

/* Declares a fixed-size binary buffer column (unsigned char field[N], N >= 1). */
#define CSQLITE_BLOB(Struct, field, col_flags) \
    { #field, CSQLITE_COL_BLOB, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      NULL, NULL, CSQLITE_NO_OFFSET }

/* Declares an integer foreign-key column referencing `RefStruct` (`ref_field`). */
#define CSQLITE_FK(Struct, field, RefStruct, ref_field, col_flags) \
    { #field, CSQLITE_COL_INT, offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      RefStruct##_table_name, #ref_field, CSQLITE_NO_OFFSET }

/*
 * Declares a nullable column paired with a `bool is_null_field` in `Struct`.
 * Must not be combined with PRIMARY KEY or NOT NULL.
 */
#define CSQLITE_NULLABLE(Struct, field, is_null_field, col_type, col_flags) \
    { #field, (col_type), offsetof(Struct, field), \
      sizeof(((Struct *)0)->field), (uint32_t)(col_flags), \
      NULL, NULL, offsetof(Struct, is_null_field) }

/*
 * Declares `<Struct>_table_name`, `<Struct>_columns`, and `<Struct>_model`
 * as static descriptors for `Struct` mapped to SQLite table `table_str`.
 */
#define CSQLITE_MODEL(Struct, table_str, ...) \
    static const char Struct##_table_name[] = table_str; \
    static const csqlite_column Struct##_columns[] = { __VA_ARGS__ }; \
    static const csqlite_model Struct##_model = { \
        Struct##_table_name, \
        sizeof(Struct), \
        Struct##_columns, \
        sizeof(Struct##_columns) / sizeof(Struct##_columns[0]) \
    }

/*
 * Validates `model` and every column descriptor (names, case-insensitive
 * uniqueness, single PK, types, sizes, struct bounds, flags, FKs, non-overlapping fields and null indicators).
 * Returns CSQLITE_OK if valid, or CSQLITE_ERR_INVALID_ARG otherwise.
 */
csqlite_status csqlite_model_validate(const csqlite_model *model);

/*
 * Returns a borrowed pointer to the primary key column in `model`,
 * or NULL if `model` is NULL, has NULL columns, or defines no PK.
 */
const csqlite_column *csqlite_model_pk(const csqlite_model *model);

/*
 * Finds a column by exact name inside `model`.
 * Returns a borrowed pointer into `model->columns`, or NULL if not found.
 */
const csqlite_column *csqlite_model_find_col(const csqlite_model *model,
                                             const char *name);

/*
 * Returns the SQLite DDL type keyword for `type` ("INTEGER", "REAL", "TEXT",
 * or "BLOB"), or NULL if `type` is unrecognized.
 */
const char *csqlite_col_type_sql(csqlite_col_type type);

/*
 * Formats the exact `CREATE TABLE IF NOT EXISTS ...` DDL for `model` into
 * caller-owned `buf` (NUL-terminated). All primary keys include NOT NULL.
 * Returns CSQLITE_ERR_INVALID_ARG if `model` is invalid or `buf == NULL`/`buf_size == 0`.
 * Returns CSQLITE_ERR_RANGE if `buf_size` is too small (setting `buf[0] = '\0'`).
 */
csqlite_status csqlite_schema_create_sql(const csqlite_model *model,
                                         char *buf,
                                         size_t buf_size);

/*
 * Creates the SQLite table for `model` (`CREATE TABLE IF NOT EXISTS ...`)
 * on the implicit default connection. Safe and idempotent to call repeatedly.
 * Returns CSQLITE_ERR_STATE if no default connection is active.
 */
csqlite_status csqlite_sync(const csqlite_model *model);

/*
 * Creates the SQLite table for `model` (`CREATE TABLE IF NOT EXISTS ...`)
 * on explicit connection `conn`. Safe and idempotent to call repeatedly.
 */
csqlite_status csqlite_sync_on(csqlite_conn *conn, const csqlite_model *model);

/*
 * Drops the SQLite table for `model` (`DROP TABLE IF EXISTS ...`)
 * on the implicit default connection. Safe and idempotent.
 * Returns CSQLITE_ERR_STATE if no default connection is active.
 */
csqlite_status csqlite_drop_table(const csqlite_model *model);

/*
 * Drops the SQLite table for `model` (`DROP TABLE IF EXISTS ...`)
 * on explicit connection `conn`. Safe and idempotent.
 */
csqlite_status csqlite_drop_table_on(csqlite_conn *conn,
                                     const csqlite_model *model);

#endif /* CSQLITE_SCHEMA_H */
