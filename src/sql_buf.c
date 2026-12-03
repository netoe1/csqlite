#include "sql_buf.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CSQLITE_SQL_BUF_INIT_CAP 64U

static bool is_ident_start(unsigned char ch)
{
    return (ch >= 'a' && ch <= 'z') ||
           (ch >= 'A' && ch <= 'Z') ||
           ch == '_';
}

static bool is_ident_cont(unsigned char ch)
{
    return is_ident_start(ch) || (ch >= '0' && ch <= '9');
}

/* Validates a bounded byte slice `[s, s + len)` as a single SQL identifier. */
static bool ident_slice_is_valid(const char *s, size_t len)
{
    size_t i = 0;

    if (s == NULL || len == 0 || len > CSQLITE_IDENT_MAX_LEN) {
        return false;
    }

    if (!is_ident_start((unsigned char)s[0])) {
        return false;
    }

    for (i = 1; i < len; i++) {
        if (!is_ident_cont((unsigned char)s[i])) {
            return false;
        }
    }

    return true;
}

/*
 * Ensures `buf` has enough capacity to hold `buf->len + extra + 1` bytes.
 * Leaves `buf` untouched if overflow or allocation failure occurs.
 */
static csqlite_status sql_buf_reserve(csqlite_sql_buf *buf, size_t extra)
{
    size_t needed = 0;
    size_t new_cap = 0;
    char *new_data = NULL;

    if (extra > SIZE_MAX - buf->len - 1U) {
        return CSQLITE_ERR_RANGE;
    }

    needed = buf->len + extra + 1U;
    if (needed <= buf->cap) {
        return CSQLITE_OK;
    }

    new_cap = (buf->cap == 0) ? CSQLITE_SQL_BUF_INIT_CAP : buf->cap;
    while (new_cap < needed) {
        if (new_cap > SIZE_MAX / 2U) {
            new_cap = needed;
            break;
        }
        new_cap *= 2U;
    }

    new_data = (char *)realloc(buf->data, new_cap);
    if (new_data == NULL) {
        return CSQLITE_ERR_NOMEM;
    }

    buf->data = new_data;
    buf->cap = new_cap;
    return CSQLITE_OK;
}

static csqlite_status sql_buf_append_bytes(csqlite_sql_buf *buf,
                                           const char *bytes,
                                           size_t len)
{
    csqlite_status st = CSQLITE_OK;

    if (len == 0) {
        return CSQLITE_OK;
    }

    st = sql_buf_reserve(buf, len);
    if (st != CSQLITE_OK) {
        return st;
    }

    memcpy(buf->data + buf->len, bytes, len);
    buf->len += len;
    buf->data[buf->len] = '\0';
    return CSQLITE_OK;
}

void csqlite_sql_buf_init(csqlite_sql_buf *buf)
{
    if (buf == NULL) {
        return;
    }

    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

void csqlite_sql_buf_destroy(csqlite_sql_buf *buf)
{
    if (buf == NULL) {
        return;
    }

    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

const char *csqlite_sql_buf_str(const csqlite_sql_buf *buf)
{
    if (buf == NULL || buf->data == NULL) {
        return "";
    }

    return buf->data;
}

size_t csqlite_sql_buf_len(const csqlite_sql_buf *buf)
{
    if (buf == NULL) {
        return 0;
    }

    return buf->len;
}

csqlite_status csqlite_sql_buf_append(csqlite_sql_buf *buf, const char *text)
{
    if (buf == NULL || text == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    return sql_buf_append_bytes(buf, text, strlen(text));
}

csqlite_status csqlite_sql_buf_append_char(csqlite_sql_buf *buf, char ch)
{
    if (buf == NULL || ch == '\0') {
        return CSQLITE_ERR_INVALID_ARG;
    }

    return sql_buf_append_bytes(buf, &ch, 1U);
}

bool csqlite_ident_is_valid(const char *ident)
{
    if (ident == NULL) {
        return false;
    }

    return ident_slice_is_valid(ident, strlen(ident));
}

csqlite_status csqlite_sql_buf_append_ident(csqlite_sql_buf *buf, const char *ident)
{
    size_t len = 0;
    csqlite_status st = CSQLITE_OK;

    if (buf == NULL || !csqlite_ident_is_valid(ident)) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    len = strlen(ident);

    /* Reserve the full quoted length upfront so allocation failure is atomic. */
    st = sql_buf_reserve(buf, len + 2U);
    if (st != CSQLITE_OK) {
        return st;
    }

    buf->data[buf->len++] = '"';
    memcpy(buf->data + buf->len, ident, len);
    buf->len += len;
    buf->data[buf->len++] = '"';
    buf->data[buf->len] = '\0';
    return CSQLITE_OK;
}

csqlite_status csqlite_sql_buf_append_qualified_ident(csqlite_sql_buf *buf,
                                                      const char *ident)
{
    const char *dot = NULL;
    size_t left_len = 0;
    size_t right_len = 0;
    csqlite_status st = CSQLITE_OK;

    if (buf == NULL || ident == NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    dot = strchr(ident, '.');
    if (dot == NULL) {
        return csqlite_sql_buf_append_ident(buf, ident);
    }

    /* Reject more than one dot (e.g., "a.b.c"). */
    if (strchr(dot + 1, '.') != NULL) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    left_len = (size_t)(dot - ident);
    right_len = strlen(dot + 1);

    if (!ident_slice_is_valid(ident, left_len) ||
        !ident_slice_is_valid(dot + 1, right_len)) {
        return CSQLITE_ERR_INVALID_ARG;
    }

    /* Reserve for `"left"."right"` upfront so errors never leave partial output. */
    st = sql_buf_reserve(buf, left_len + right_len + 5U);
    if (st != CSQLITE_OK) {
        return st;
    }

    buf->data[buf->len++] = '"';
    memcpy(buf->data + buf->len, ident, left_len);
    buf->len += left_len;
    buf->data[buf->len++] = '"';
    buf->data[buf->len++] = '.';
    buf->data[buf->len++] = '"';
    memcpy(buf->data + buf->len, dot + 1, right_len);
    buf->len += right_len;
    buf->data[buf->len++] = '"';
    buf->data[buf->len] = '\0';
    return CSQLITE_OK;
}
