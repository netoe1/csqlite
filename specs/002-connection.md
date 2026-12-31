# Spec 002: Connection Lifecycle

- **Status**: Implemented
- **Module**: `connection`

## 1. Overview & Motivation
All database operations in `csqlite` require a managed SQLite connection handle. To keep the common single-database case effortless while still supporting multiple simultaneous databases, this specification provides both:
1. An **implicit default connection** (`csqlite_connect`, `csqlite_disconnect`, `csqlite_default_conn`, `csqlite_error`) so callers do not have to pass a handle everywhere.
2. **Explicit connection handles** (`csqlite_open`, `csqlite_close`, `csqlite_last_error`) for multi-database applications.

Both layers enforce `PRAGMA foreign_keys = ON;`, avoid leaking `<sqlite3.h>` into public headers, and return clear `csqlite_status` codes.

## 2. Scope & Non-Goals
### In Scope
- Opaque `csqlite_conn` type.
- Explicit multi-DB lifecycle: `csqlite_open`, `csqlite_close`, `csqlite_last_error`.
- Implicit default connection lifecycle: `csqlite_connect`, `csqlite_disconnect`, `csqlite_default_conn`, `csqlite_error`.
- Executing non-parameterized SQL statements (`csqlite_exec`) for internal/DDL/pragma use.
- Reading `csqlite_last_insert_rowid` and `csqlite_changes`.

### Out of Scope (Non-Goals)
- Explicit and callback-based transactions — covered in `specs/003-transactions.md`.
- Parameterized queries and prepared statement builders — covered in Phase 2.
- Connection pooling or multi-threaded shared connection locking.

## 3. Public C11 API
```c
/* Header: include/csqlite/connection.h */
#ifndef CSQLITE_CONNECTION_H
#define CSQLITE_CONNECTION_H

#include <stdbool.h>
#include <stdint.h>

#include "csqlite/error.h"

typedef struct csqlite_conn csqlite_conn;

/* Default (implicit) connection API — recommended for single-database apps */
csqlite_status csqlite_connect(const char *path);
csqlite_status csqlite_disconnect(void);
csqlite_conn *csqlite_default_conn(void);
const char *csqlite_error(void);

/* Explicit connection API — for multi-database apps or isolated handles */
csqlite_status csqlite_open(const char *path, csqlite_conn **out_conn);
csqlite_status csqlite_close(csqlite_conn *conn);
const char *csqlite_last_error(const csqlite_conn *conn);
csqlite_status csqlite_exec(csqlite_conn *conn, const char *sql);
int64_t csqlite_last_insert_rowid(const csqlite_conn *conn);
int csqlite_changes(const csqlite_conn *conn);

#endif /* CSQLITE_CONNECTION_H */
```

## 4. Behavior & Invariants
- `csqlite_open(path, out_conn)`:
  - Sets `*out_conn = NULL` on entry (when `out_conn != NULL`).
  - Validates `path != NULL`, `path[0] != '\0'`, and `out_conn != NULL`.
  - Allocates `csqlite_conn` and opens the database with `sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL)`.
  - Require SQLite 3.29.0 or newer at build and runtime. Disable double-quoted string literals for DML and DDL on each connection before use. Unsupported runtimes or configuration failures return `CSQLITE_ERR_OPEN` with the same cleanup as open failure. Use single quotes for strings in raw SQL.
  - Executes `PRAGMA foreign_keys = ON;` on the newly opened connection.
  - On success, writes the allocated pointer into `*out_conn` and returns `CSQLITE_OK`.
- `csqlite_close(conn)`:
  - If `conn == NULL`, returns `CSQLITE_OK` (no-op).
  - During a transaction callback, reject closing its connection with `CSQLITE_ERR_STATE`, including through disconnect.
  - Calls `sqlite3_close(conn->db)`. If `SQLITE_BUSY` is returned (e.g., unfinalized statements), leaves `conn` intact and returns `CSQLITE_ERR_STATE`.
  - If `conn == csqlite_default_conn()`, clears the internal default connection pointer to `NULL` before freeing `conn` so it never dangles.
  - On success, sets `conn->db = NULL`, frees `conn`, and returns `CSQLITE_OK`.
- `csqlite_connect(path)`:
  - If an active default connection already exists, returns `CSQLITE_ERR_STATE` without modifying the existing connection.
  - Calls `csqlite_open(path, &conn)` and on `CSQLITE_OK` stores `conn` as the active default connection.
  - On failure, the active default connection remains `NULL` and the error code from `csqlite_open()` is returned.
- `csqlite_disconnect(void)`:
  - If no default connection is active, returns `CSQLITE_OK` (idempotent no-op).
  - Otherwise delegates to `csqlite_close()` on the active default connection, clearing it to `NULL` on success (or keeping it intact on `CSQLITE_ERR_STATE`).
- `csqlite_default_conn(void)`:
  - Returns the currently active default `csqlite_conn *`, or `NULL` when disconnected.
- `csqlite_last_error(conn)`:
  - If `conn == NULL` or `conn->db == NULL`, returns `"no active connection"`.
  - Otherwise returns the preserved transaction failure message, if available, or `sqlite3_errmsg(conn->db)`. The preserved message is cleared on the next SQL execution attempt.
- `csqlite_error(void)`:
  - Equivalent to `csqlite_last_error(csqlite_default_conn())`.
- `csqlite_exec(conn, sql)`:
  - Validates `conn != NULL`, `conn->db != NULL`, `sql != NULL`, and `sql[0] != '\0'`.
  - Calls `sqlite3_exec(conn->db, sql, NULL, NULL, &errmsg)` and always calls `sqlite3_free(errmsg)`.
  - Maps SQLite error codes (masking off extended result bits via `sqlite_rc & 0xFF` to inspect the primary result code) to `csqlite_status`:
    - `SQLITE_OK` -> `CSQLITE_OK`
    - `SQLITE_CONSTRAINT` -> `CSQLITE_ERR_CONSTRAINT`
    - `SQLITE_NOMEM` -> `CSQLITE_ERR_NOMEM`
    - `SQLITE_IOERR` -> `CSQLITE_ERR_IO`
    - `SQLITE_BUSY` or `SQLITE_AUTH` -> `CSQLITE_ERR_STATE`
    - `SQLITE_RANGE` -> `CSQLITE_ERR_RANGE`
    - Any other non-zero code -> `CSQLITE_ERR_SQL`
- `csqlite_last_insert_rowid(conn)` and `csqlite_changes(conn)`:
  - Return `0` when `conn == NULL` or `conn->db == NULL`.
  - Otherwise delegate to `sqlite3_last_insert_rowid(conn->db)` and `sqlite3_changes(conn->db)`.

## 5. Memory & Resource Ownership
- `csqlite_open()` allocates `csqlite_conn` on the heap; the caller owns it and must release it with `csqlite_close()`.
- `csqlite_connect()` owns the default `csqlite_conn` internally and releases it on `csqlite_disconnect()`.
- Passing `csqlite_default_conn()` directly to `csqlite_close()` is safe and automatically resets the default pointer to `NULL`.
- If `sqlite3_open_v2()` or `PRAGMA foreign_keys = ON;` fails, `csqlite_open()` closes any non-`NULL` `sqlite3*` handle, frees `csqlite_conn`, and ensures `*out_conn == NULL`.
- `csqlite_last_error()` and `csqlite_error()` return pointers managed by SQLite or the connection (or a static string literal); callers must never free them.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `path == NULL`, `path[0] == '\0'`, or `out_conn == NULL` | `CSQLITE_ERR_INVALID_ARG` | `*out_conn` set to `NULL` if non-`NULL`; default unchanged |
| `csqlite_connect()` while default already open | `CSQLITE_ERR_STATE` | Existing default connection remains open |
| Allocation failure in `csqlite_open` / `csqlite_connect` | `CSQLITE_ERR_NOMEM` | `*out_conn = NULL`; default unchanged |
| `sqlite3_open_v2` or pragma failure | `CSQLITE_ERR_OPEN` | Partial handle closed and memory freed; `*out_conn = NULL` |
| `csqlite_close(NULL)` or `csqlite_disconnect()` when disconnected | `CSQLITE_OK` | No-op |
| `sqlite3_close` returns `SQLITE_BUSY` | `CSQLITE_ERR_STATE` | Connection remains open and valid |
| Invalid args to `csqlite_exec` | `CSQLITE_ERR_INVALID_ARG` | No SQL executed |
| Constraint violation in `csqlite_exec` | `CSQLITE_ERR_CONSTRAINT` | SQLite error string freed |
| SQL syntax/runtime error in `csqlite_exec` | `CSQLITE_ERR_SQL` | SQLite error string freed |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject double-quoted string literals in SELECT and CREATE TABLE AS SELECT.
- [x] **Happy path (explicit)**: Open `":memory:"`, create a table, insert a row, verify `csqlite_last_insert_rowid() == 1` and `csqlite_changes() == 1`, close cleanly.
- [x] **Foreign keys enabled**: Create parent/child tables with `FOREIGN KEY`, attempt inserting an orphan child row, verify `CSQLITE_ERR_CONSTRAINT`.
- [x] **Error paths (`csqlite_open`)**: `NULL` path, empty `""` path, `NULL` out_conn, and invalid directory path (`/nonexistent_dir_csqlite_test/db.sqlite`) all return expected error codes and leave `*out_conn == NULL`.
- [x] **Error paths (`csqlite_exec` & `csqlite_last_error`)**: `NULL` conn, `NULL` sql, empty `""` sql, invalid SQL syntax returns `CSQLITE_ERR_SQL` and populates non-empty `csqlite_last_error(conn)`; `csqlite_last_error(NULL)` returns `"no active connection"`.
- [x] **Null-safe helpers**: `csqlite_close(NULL)` returns `CSQLITE_OK`; `csqlite_last_insert_rowid(NULL) == 0`; `csqlite_changes(NULL) == 0`.
- [x] **Default connection lifecycle**: Disconnected `csqlite_default_conn() == NULL`, `csqlite_error()` returns `"no active connection"`, `csqlite_disconnect()` returns `CSQLITE_OK`; `csqlite_connect(":memory:")` succeeds; second `csqlite_connect()` returns `CSQLITE_ERR_STATE`; `csqlite_exec(csqlite_default_conn(), "INVALID;")` populates `csqlite_error()`; `csqlite_disconnect()` resets `csqlite_default_conn()` to `NULL` and second `csqlite_disconnect()` is a no-op.
- [x] **Default connection invalid args & close sync**: `csqlite_connect(NULL)`, `csqlite_connect("")`, and `csqlite_connect("/nonexistent_dir_csqlite_test/db.sqlite")` return expected errors and keep `csqlite_default_conn() == NULL`; closing `csqlite_default_conn()` via `csqlite_close()` resets `csqlite_default_conn()` to `NULL`.
- [x] **Regression check**: All existing (`error`) and new (`connection`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
