#ifndef CSQLITE_SQL_BUF_H
#define CSQLITE_SQL_BUF_H

#include <stdbool.h>
#include <stddef.h>

#include "csqlite/error.h"

/* Maximum allowed byte length for a single SQL identifier (table/column). */
#define CSQLITE_IDENT_MAX_LEN 128U

/*
 * Internal growable NUL-terminated SQL string buffer.
 * Initialize with csqlite_sql_buf_init() and release with csqlite_sql_buf_destroy().
 */
typedef struct csqlite_sql_buf {
    char *data; /* Heap-allocated NUL-terminated buffer, or NULL when empty */
    size_t len; /* Current string length in bytes (excluding NUL terminator) */
    size_t cap; /* Total allocated capacity in bytes */
} csqlite_sql_buf;

/* Zero-initializes `buf`. Safe no-op if `buf` is NULL. */
void csqlite_sql_buf_init(csqlite_sql_buf *buf);

/* Frees `buf->data` and resets all fields to zero. Safe on NULL and repeatable. */
void csqlite_sql_buf_destroy(csqlite_sql_buf *buf);

/*
 * Returns the current NUL-terminated SQL string, or "" if `buf` is NULL/empty.
 * Borrowed pointer valid until the next mutation or destroy of `buf`.
 */
const char *csqlite_sql_buf_str(const csqlite_sql_buf *buf);

/* Returns the current string length in bytes, or 0 if `buf` is NULL. */
size_t csqlite_sql_buf_len(const csqlite_sql_buf *buf);

/* Appends NUL-terminated `text` to `buf`, growing capacity as needed. */
csqlite_status csqlite_sql_buf_append(csqlite_sql_buf *buf, const char *text);

/* Appends a single non-NUL character `ch` to `buf`. */
csqlite_status csqlite_sql_buf_append_char(csqlite_sql_buf *buf, char ch);

/*
 * Returns true if `ident` is a safe SQL identifier:
 * ASCII [A-Za-z_][A-Za-z0-9_]* with length between 1 and CSQLITE_IDENT_MAX_LEN.
 */
bool csqlite_ident_is_valid(const char *ident);

/* Validates `ident` and appends it wrapped in SQL double quotes ("ident"). */
csqlite_status csqlite_sql_buf_append_ident(csqlite_sql_buf *buf, const char *ident);

/*
 * Validates and appends either a simple identifier ("col") or a
 * dot-qualified pair ("table"."col"). Rejects invalid segments without mutating `buf`.
 */
csqlite_status csqlite_sql_buf_append_qualified_ident(csqlite_sql_buf *buf,
                                                      const char *ident);

#endif /* CSQLITE_SQL_BUF_H */
