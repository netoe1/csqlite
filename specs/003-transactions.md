# Spec 003: Transactions

- **Status**: Implemented
- **Module**: `connection`

## 1. Overview & Motivation
Atomic multi-step database operations require explicit transaction control so partial writes can be committed together or rolled back cleanly on error. This specification adds `begin`, `commit`, `rollback`, and transaction-state inspection to the Connection layer.

## 2. Scope & Non-Goals
### In Scope
- Starting a transaction (`csqlite_begin`).
- Committing an active transaction (`csqlite_commit`).
- Rolling back an active transaction (`csqlite_rollback`).
- Querying whether a connection currently has an active transaction (`csqlite_in_transaction`).

### Out of Scope (Non-Goals)
- Nested transactions / `SAVEPOINT` support (may be added in a future spec).
- Custom transaction isolation modes (`IMMEDIATE`, `EXCLUSIVE`).

## 3. Public C11 API
```c
/* Header: include/csqlite/connection.h */
#include <stdbool.h>

csqlite_status csqlite_begin(csqlite_conn *conn);
csqlite_status csqlite_commit(csqlite_conn *conn);
csqlite_status csqlite_rollback(csqlite_conn *conn);
bool csqlite_in_transaction(const csqlite_conn *conn);
```

## 4. Behavior & Invariants
- Transaction state is queried directly from SQLite via `sqlite3_get_autocommit(conn->db) == 0`, ensuring the reported state always matches SQLite's true state even after automatic rollbacks.
- `csqlite_begin(conn)`:
  - Validates `conn != NULL && conn->db != NULL`.
  - If already in a transaction, returns `CSQLITE_ERR_STATE` without altering the active transaction.
  - Executes `BEGIN TRANSACTION;`.
- `csqlite_commit(conn)`:
  - Validates `conn != NULL && conn->db != NULL`.
  - If not in a transaction, returns `CSQLITE_ERR_STATE`.
  - Executes `COMMIT;`.
- `csqlite_rollback(conn)`:
  - Validates `conn != NULL && conn->db != NULL`.
  - If not in a transaction, returns `CSQLITE_ERR_STATE`.
  - Executes `ROLLBACK;`.
- `csqlite_in_transaction(conn)`:
  - Returns `false` if `conn == NULL` or `conn->db == NULL`.
  - Otherwise returns `true` when SQLite is not in autocommit mode, `false` otherwise.

## 5. Memory & Resource Ownership
- No heap allocations are performed by transaction functions.
- All SQLite error strings produced internally are freed immediately via `csqlite_exec()`.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `conn == NULL` or closed handle | `CSQLITE_ERR_INVALID_ARG` | No state modified |
| `csqlite_begin()` while already in a transaction | `CSQLITE_ERR_STATE` | Existing transaction remains active |
| `csqlite_commit()` with no active transaction | `CSQLITE_ERR_STATE` | No state modified |
| `csqlite_rollback()` with no active transaction | `CSQLITE_ERR_STATE` | No state modified |
| SQLite failure executing transaction statement | Mapped `csqlite_status` | Error message available via `csqlite_last_error()` |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] **Commit persists changes**: Begin transaction, insert a row, verify `csqlite_in_transaction() == true`, commit, verify `csqlite_in_transaction() == false`, verify the row persists.
- [x] **Rollback reverts changes**: Begin transaction, insert a row, rollback, verify `csqlite_in_transaction() == false`, verify the row was reverted.
- [x] **Invalid state transitions**: Commit/rollback outside a transaction return `CSQLITE_ERR_STATE`; calling `csqlite_begin()` twice returns `CSQLITE_ERR_STATE` and leaves the first transaction active.
- [x] **NULL arguments**: `csqlite_begin(NULL)`, `csqlite_commit(NULL)`, and `csqlite_rollback(NULL)` return `CSQLITE_ERR_INVALID_ARG`; `csqlite_in_transaction(NULL)` returns `false`.
- [x] **Regression check**: All existing (`error`, `connection`) and new (`transactions`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
