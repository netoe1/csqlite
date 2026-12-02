# Spec 001: Error Handling & Status Codes

- **Status**: Implemented
- **Module**: `error`

## 1. Overview & Motivation
Every public function in `csqlite` must report success or failure cleanly without calling `exit()` or printing directly to `stdout`/`stderr`. This specification defines the shared `csqlite_status` error code enumeration and a helper to convert any status code into a human-readable, static English string.

## 2. Scope & Non-Goals
### In Scope
- `csqlite_status` enum covering success and standard library/SQLite failure categories.
- `csqlite_status_str(csqlite_status status)` function returning a constant string description.

### Out of Scope (Non-Goals)
- Per-connection dynamic SQLite error messages (covered in `specs/002-connection.md`).
- Logging callbacks or formatted error buffers.

## 3. Public C11 API
```c
/* Header: include/csqlite/error.h */
#ifndef CSQLITE_ERROR_H
#define CSQLITE_ERROR_H

typedef enum csqlite_status {
    CSQLITE_OK = 0,
    CSQLITE_ERR_INVALID_ARG,
    CSQLITE_ERR_NOMEM,
    CSQLITE_ERR_OPEN,
    CSQLITE_ERR_SQL,
    CSQLITE_ERR_CONSTRAINT,
    CSQLITE_ERR_NOT_FOUND,
    CSQLITE_ERR_STATE,
    CSQLITE_ERR_RANGE,
    CSQLITE_ERR_IO,
    CSQLITE_ERR_INTERNAL
} csqlite_status;

const char *csqlite_status_str(csqlite_status status);

#endif /* CSQLITE_ERROR_H */
```

## 4. Behavior & Invariants
- `CSQLITE_OK` is guaranteed to have integer value `0`.
- All error codes are strictly positive distinct integers.
- `csqlite_status_str(status)` returns a non-`NULL`, non-empty, null-terminated English string for every defined `csqlite_status` value:
  - `CSQLITE_OK` -> `"ok"`
  - `CSQLITE_ERR_INVALID_ARG` -> `"invalid argument"`
  - `CSQLITE_ERR_NOMEM` -> `"out of memory"`
  - `CSQLITE_ERR_OPEN` -> `"failed to open database"`
  - `CSQLITE_ERR_SQL` -> `"sql error"`
  - `CSQLITE_ERR_CONSTRAINT` -> `"constraint violation"`
  - `CSQLITE_ERR_NOT_FOUND` -> `"not found"`
  - `CSQLITE_ERR_STATE` -> `"invalid state"`
  - `CSQLITE_ERR_RANGE` -> `"value out of range"`
  - `CSQLITE_ERR_IO` -> `"i/o error"`
  - `CSQLITE_ERR_INTERNAL` -> `"internal error"`
- For any unrecognized or out-of-range integer cast to `csqlite_status`, `csqlite_status_str()` returns `"unknown error"`.

## 5. Memory & Resource Ownership
- `csqlite_status_str()` returns a pointer to a string literal with static storage duration.
- No heap allocation is performed; callers must not free or modify the returned pointer.

## 6. Error Handling
| Condition | Return Value | Side Effects / Cleanup |
| :--- | :--- | :--- |
| Valid `csqlite_status` value | Matching static description string | None |
| Unknown / out-of-range enum value | `"unknown error"` | None |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] **Happy path**: `CSQLITE_OK == 0` and every defined `csqlite_status` value maps to its exact documented string.
- [x] **Edge case**: Negative value `(csqlite_status)-1` and large value `(csqlite_status)999` both return `"unknown error"` and never return `NULL`.
- [x] **Regression check**: Full test suite passes cleanly under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
