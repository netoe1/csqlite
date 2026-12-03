# Spec 004: Internal Dynamic SQL Buffer & Identifier Safety

- **Status**: Implemented
- **Module**: `query` (internal foundation)

## 1. Overview & Motivation
The Query Builder and Schema DDL layers need a safe, leak-free way to construct SQL strings of arbitrary length without unsafe C string functions (`sprintf`, `strcpy`, `strcat`) and without allowing SQL injection through table or column names. This specification defines an internal dynamic SQL string buffer (`csqlite_sql_buf`) and strict SQL identifier validation and quoting helpers.

## 2. Scope & Non-Goals
### In Scope
- Internal dynamic string buffer (`csqlite_sql_buf`) with init, destroy, append string, append char, length, and NUL-terminated string access.
- Strict SQL identifier validation (`csqlite_ident_is_valid`): ASCII `[A-Za-z_][A-Za-z0-9_]*`, max length 128 bytes.
- Safe double-quoted identifier appending (`csqlite_sql_buf_append_ident`) and `table.column` qualified identifier appending (`csqlite_sql_buf_append_qualified_ident`).

### Out of Scope (Non-Goals)
- Public exposure in `include/csqlite/` (this module is internal to `src/` and tested directly by `tests/`).
- Runtime value binding or SQL execution (covered in `specs/005-params-and-execution.md`).
- Arbitrary Unicode or spaces inside SQL identifiers.

## 3. Internal C11 API
```c
/* Header: src/sql_buf.h */
#ifndef CSQLITE_SQL_BUF_H
#define CSQLITE_SQL_BUF_H

#include <stdbool.h>
#include <stddef.h>

#include "csqlite/error.h"

#define CSQLITE_IDENT_MAX_LEN 128U

typedef struct csqlite_sql_buf {
    char *data;
    size_t len;
    size_t cap;
} csqlite_sql_buf;

void csqlite_sql_buf_init(csqlite_sql_buf *buf);
void csqlite_sql_buf_destroy(csqlite_sql_buf *buf);
const char *csqlite_sql_buf_str(const csqlite_sql_buf *buf);
size_t csqlite_sql_buf_len(const csqlite_sql_buf *buf);

csqlite_status csqlite_sql_buf_append(csqlite_sql_buf *buf, const char *text);
csqlite_status csqlite_sql_buf_append_char(csqlite_sql_buf *buf, char ch);

bool csqlite_ident_is_valid(const char *ident);
csqlite_status csqlite_sql_buf_append_ident(csqlite_sql_buf *buf, const char *ident);
csqlite_status csqlite_sql_buf_append_qualified_ident(csqlite_sql_buf *buf, const char *ident);

#endif /* CSQLITE_SQL_BUF_H */
```

## 4. Behavior & Invariants
- `csqlite_sql_buf_init(buf)` zero-initializes `buf` (`data = NULL`, `len = 0`, `cap = 0`); safe no-op if `buf == NULL`.
- `csqlite_sql_buf_destroy(buf)` frees `buf->data` and resets all fields to zero; safe on `NULL` and safe to call repeatedly.
- `csqlite_sql_buf_str(buf)` always returns a valid NUL-terminated string (`""` when `buf == NULL` or empty).
- `csqlite_sql_buf_append(buf, text)`:
  - Appends `text` and maintains a trailing `'\0'`.
  - Empty string `""` is a valid no-op returning `CSQLITE_OK`.
  - Grows capacity geometrically (starting at 64 bytes, doubling as needed) with overflow checks.
- `csqlite_sql_buf_append_char(buf, ch)` appends a single non-NUL byte `ch`.
- `csqlite_ident_is_valid(ident)` returns `true` if and only if:
  - `ident != NULL` and `1 <= strlen(ident) <= CSQLITE_IDENT_MAX_LEN`.
  - `ident[0]` is `[A-Za-z_]`.
  - Every subsequent character is `[A-Za-z0-9_]`.
- `csqlite_sql_buf_append_ident(buf, ident)` validates `ident` and appends `"<ident>"`.
- `csqlite_sql_buf_append_qualified_ident(buf, ident)`:
  - If `ident` contains no `.`, behaves identically to `csqlite_sql_buf_append_ident`.
  - If `ident` contains exactly one `.`, splits into `left` and `right`, validates both with `csqlite_ident_is_valid()`, and appends `"<left>"."<right>"`.
  - Rejects leading dot (`.col`), trailing dot (`tbl.`), or multiple dots (`a.b.c`) with `CSQLITE_ERR_INVALID_ARG` without mutating `buf`.

## 5. Memory & Resource Ownership
- `csqlite_sql_buf` owns `buf->data` on the heap; callers must release it via `csqlite_sql_buf_destroy()`.
- On `realloc` failure (`CSQLITE_ERR_NOMEM`), the existing `buf->data`, `buf->len`, and `buf->cap` remain intact and valid.
- `csqlite_sql_buf_str()` returns a borrowed pointer valid until the next mutation or destroy call on `buf`.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `buf == NULL` or `text == NULL` in `append` | `CSQLITE_ERR_INVALID_ARG` | Buffer unchanged |
| `buf == NULL` or `ch == '\0'` in `append_char` | `CSQLITE_ERR_INVALID_ARG` | Buffer unchanged |
| Invalid or injection-like identifier | `CSQLITE_ERR_INVALID_ARG` | Buffer unchanged |
| Size arithmetic overflow | `CSQLITE_ERR_RANGE` | Buffer unchanged |
| Allocation/reallocation failure | `CSQLITE_ERR_NOMEM` | Previous buffer contents preserved |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] **Buffer growth & empty state**: Newly initialized buffer returns `""` and length `0`; appending strings across multiple reallocations (beyond 64/128/256 bytes) produces exact concatenated output.
- [x] **Append empty string & char**: Appending `""` is a no-op; `append_char` appends characters and rejects `'\0'`.
- [x] **Identifier validation**: Accepts `users`, `_id`, `user_name_2`, 128-char identifier; rejects `NULL`, `""`, `123abc`, 129-char identifier, spaces, quotes (`"users"`), semicolons (`users; DROP TABLE x`), dashes (`users--`), and dots (`a.b`).
- [x] **Quoted & qualified identifiers**: `append_ident("users")` produces `"users"`; `append_qualified_ident("users.id")` produces `"users"."id"`; invalid qualified inputs (`".id"`, `"users."`, `"a.b.c"`, `"users.id;--"`) return `CSQLITE_ERR_INVALID_ARG` without modifying the buffer.
- [x] **Null-safety & idempotent destroy**: Passing `NULL` to `init`, `destroy`, `str`, `len`, `append`, `append_ident` behaves safely; calling `destroy` twice causes no double-free.
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`) and new (`sql_buf`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
