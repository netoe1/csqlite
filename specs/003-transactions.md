# Spec 003: Transactions

- **Status**: Implemented
- **Module**: `connection`

## 1. Overview & Motivation
Atomic multi-step database operations require reliable transaction management so partial writes are either committed together or rolled back cleanly on error. To relieve application developers from manually wiring `begin`/`commit`/`rollback` boilerplate on every error path, this specification adds **automatic callback-based transactions** (`csqlite_transaction`, `csqlite_transaction_on`) on top of the low-level `csqlite_begin`, `csqlite_commit`, `csqlite_rollback`, and `csqlite_in_transaction` primitives.

## 2. Scope & Non-Goals
### In Scope
- Automatic callback-based transactions on the default connection (`csqlite_transaction`).
- Automatic callback-based transactions on an explicit connection handle (`csqlite_transaction_on`).
- Low-level transaction control (`csqlite_begin`, `csqlite_commit`, `csqlite_rollback`).
- Querying whether a connection currently has an active transaction (`csqlite_in_transaction`).

### Out of Scope (Non-Goals)
- Nested transactions / `SAVEPOINT` support (may be added in a future spec).
- Custom transaction isolation modes (`IMMEDIATE`, `EXCLUSIVE`).

## 3. Public C11 API
```c
/* Extensions to Header: include/csqlite/connection.h
 * (which already provides <stdbool.h>, <stdint.h>, "csqlite/error.h",
 * and `typedef struct csqlite_conn csqlite_conn;`)
 */

typedef csqlite_status (*csqlite_tx_fn)(csqlite_conn *conn, void *ctx);

csqlite_status csqlite_transaction(csqlite_tx_fn fn, void *ctx);
csqlite_status csqlite_transaction_on(csqlite_conn *conn,
                                      csqlite_tx_fn fn,
                                      void *ctx);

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
- `csqlite_transaction_on(conn, fn, ctx)`:
  - Returns `CSQLITE_ERR_INVALID_ARG` if `conn == NULL`, `conn->db == NULL`, or `fn == NULL` (without calling `fn`).
  - Calls `csqlite_begin(conn)`. If `begin` fails (e.g., already in a transaction -> `CSQLITE_ERR_STATE`), returns that status immediately without invoking `fn`.
  - Invokes `st = fn(conn, ctx)` inside the active transaction (`ctx` may be `NULL`).
  - The callback borrows the connection. Closing it directly or via disconnect, explicitly beginning/committing/rolling back, or executing raw SQL transaction/savepoint control returns `CSQLITE_ERR_STATE` until the callback returns. SQLite authorization rejects transaction control even in stacked SQL. If SQLite automatically rolls back, subsequent SQL execution during the callback returns `CSQLITE_ERR_STATE` to prevent autocommit writes.
  - If `st == CSQLITE_OK`, calls `csqlite_commit(conn)` and returns the commit status. On commit failure attempt rollback if still active, preserving the commit status and SQLite error message when allocation permits. Preserve a callback SQLite error message across automatic rollback as well.
  - If `st != CSQLITE_OK`, checks `csqlite_in_transaction(conn)` and calls `csqlite_rollback(conn)` if still active, then returns the callback's original status `st`.
- `csqlite_transaction(fn, ctx)`:
  - Returns `CSQLITE_ERR_INVALID_ARG` if `fn == NULL`.
  - Returns `CSQLITE_ERR_STATE` if `csqlite_default_conn() == NULL`.
  - Otherwise delegates directly to `csqlite_transaction_on(csqlite_default_conn(), fn, ctx)`.

## 5. Memory & Resource Ownership
- Automatic rollback may copy the SQLite error message to connection-owned storage, freed on the next SQL execution attempt or connection close.
- `ctx` is an opaque caller-owned pointer passed directly to `fn`; `csqlite` never dereferences or frees `ctx`.
- SQLite error strings allocated by `sqlite3_exec()` are freed immediately; preserved errors are connection-owned.

## 6. Error Handling
| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `conn == NULL`, closed handle, or `fn == NULL` | `CSQLITE_ERR_INVALID_ARG` | No state modified; `fn` not called |
| `csqlite_transaction()` with no active default connection | `CSQLITE_ERR_STATE` | `fn` not called |
| `csqlite_begin()` or `csqlite_transaction*()` while already in a transaction | `CSQLITE_ERR_STATE` | Existing transaction remains active; `fn` not called |
| `csqlite_commit()` or `csqlite_rollback()` with no active transaction | `CSQLITE_ERR_STATE` | No state modified |
| Callback returns non-`CSQLITE_OK` error `st` | Callback's `st` | Active transaction rolled back automatically |
| Explicit transaction control or further SQL after automatic rollback inside callback | `CSQLITE_ERR_STATE` | No transaction-control or further SQL statement is executed |
| SQLite failure executing transaction statement | Mapped `csqlite_status` | Error message available via `csqlite_last_error()` |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject direct and raw transaction control during callbacks; reject further SQL after automatic rollback; preserve deferred commit error details.
- [x] Verify deferred FK commit failure rolls back and both close paths reject callback attempts without invalidating the handle.
- [x] **Commit persists changes**: Begin transaction, insert a row, verify `csqlite_in_transaction() == true`, commit, verify `csqlite_in_transaction() == false`, verify the row persists.
- [x] **Rollback reverts changes**: Begin transaction, insert a row, rollback, verify `csqlite_in_transaction() == false`, verify the row was reverted.
- [x] **Invalid state transitions**: Commit/rollback outside a transaction return `CSQLITE_ERR_STATE`; calling `csqlite_begin()` twice returns `CSQLITE_ERR_STATE` and leaves the first transaction active.
- [x] **NULL arguments**: `csqlite_begin(NULL)`, `csqlite_commit(NULL)`, and `csqlite_rollback(NULL)` return `CSQLITE_ERR_INVALID_ARG`; `csqlite_in_transaction(NULL)` returns `false`.
- [x] **Callback commit (`csqlite_transaction_on`)**: Callback inserts a row, sees `csqlite_in_transaction(conn) == true`, returns `CSQLITE_OK`; transaction auto-commits and row persists.
- [x] **Callback rollback (`csqlite_transaction_on`)**: Callback inserts a row and returns `CSQLITE_ERR_RANGE`; `csqlite_transaction_on()` returns `CSQLITE_ERR_RANGE`, leaves `!csqlite_in_transaction(conn)`, and rolls back the insert.
- [x] **Default connection callback (`csqlite_transaction`) & errors**: Returns `CSQLITE_ERR_STATE` when disconnected, `CSQLITE_ERR_INVALID_ARG` on `NULL` callback, commits cleanly when connected via `csqlite_connect(":memory:")`, and rejects nested `csqlite_transaction()` calls with `CSQLITE_ERR_STATE`.
- [x] **Regression check**: All existing (`error`, `connection`) and new (`transactions`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
