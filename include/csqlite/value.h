#ifndef CSQLITE_VALUE_H
#define CSQLITE_VALUE_H

#include <stddef.h>
#include <stdint.h>

/*
 * Supported SQLite parameter value types used across the Query Builder
 * and Mini-ORM layers without exposing <sqlite3.h> to public consumers.
 */
typedef enum csqlite_value_type {
    CSQLITE_VAL_NULL = 0, /* SQL NULL */
    CSQLITE_VAL_INT,      /* 64-bit signed integer */
    CSQLITE_VAL_REAL,     /* 64-bit IEEE-754 floating-point number */
    CSQLITE_VAL_TEXT,     /* NUL-terminated UTF-8 text */
    CSQLITE_VAL_BLOB      /* Arbitrary byte array with explicit length */
} csqlite_value_type;

/*
 * Tagged union carrying a single typed SQL parameter value.
 * Construct values with csqlite_null(), csqlite_int(), csqlite_real(),
 * csqlite_text(), and csqlite_blob().
 */
typedef struct csqlite_value {
    csqlite_value_type type;
    union {
        int64_t i64;
        double f64;
        const char *text;
        struct {
            const void *data;
            size_t size;
        } blob;
    } as;
} csqlite_value;

/* Returns a SQL NULL value. */
csqlite_value csqlite_null(void);

/* Returns a 64-bit integer value. */
csqlite_value csqlite_int(int64_t v);

/* Returns a double-precision value. Binding NaN returns CSQLITE_ERR_RANGE. */
csqlite_value csqlite_real(double v);

/*
 * Returns a TEXT value borrowing `s`.
 * If `s` is NULL, returns a SQL NULL value (csqlite_null()).
 */
csqlite_value csqlite_text(const char *s);

/*
 * Returns a BLOB value borrowing `data` of `size` bytes.
 * If `data == NULL && size == 0`, returns a SQL NULL value.
 */
csqlite_value csqlite_blob(const void *data, size_t size);

#endif /* CSQLITE_VALUE_H */
