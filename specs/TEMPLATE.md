# Spec NNN: <Feature Name>

- **Status**: Draft | Approved | Implemented
- **Module**: `<connection | query | schema | orm | error>`

## 1. Overview & Motivation
Briefly describe what problem this feature solves and why it is needed.

## 2. Scope & Non-Goals
### In Scope
- Concrete capability 1
- Concrete capability 2

### Out of Scope (Non-Goals)
- Explicitly state what this spec will NOT implement.

## 3. Public C11 API
Define exact headers, types, structs, enums, macros, and function prototypes.

```c
/* Header: include/csqlite/<module>.h */

typedef struct csqlite_<name> csqlite_<name>;

csqlite_status csqlite_<action>(/* exact parameters */);
```

## 4. Behavior & Invariants
- Step-by-step expected behavior.
- Exact SQL format and parameter binding rules (if applicable).
- State transitions and preconditions/postconditions.

## 5. Memory & Resource Ownership
- Who allocates and who frees each struct, buffer, or SQLite handle.
- Exact behavior when `NULL`, empty strings, or zero lengths are passed.
- Idempotency guarantees for destroy/close functions.

## 6. Error Handling
Map every failure condition to its exact `csqlite_status` return code:

| Condition | Return Code | Side Effects / Cleanup |
| :--- | :--- | :--- |
| `NULL` required argument | `CSQLITE_ERR_INVALID_ARG` | No state modified |
| Allocation failure | `CSQLITE_ERR_NOMEM` | All partial allocations freed |

## 7. Automated Regression Test Cases & Acceptance Criteria
List concrete, verifiable test cases that must exist in `tests/` and pass:

- [ ] **Happy path**: ...
- [ ] **Edge case**: ...
- [ ] **Error path**: ...
- [ ] **Regression check**: All previously existing tests continue to pass under `make test` and `make ASAN=1 test`.
