# Spec 011: Didactic Usage Guide & Verification Documentation

- **Status**: Implemented
- **Module**: `docs`

## 1. Overview & Motivation
With Phases 0–5 (`specs/001`–`010`) implemented and verified, developers need a single, fast, didactic, and objective guide (`docs/USAGE.md`) to:
1. Verify in under a minute that `csqlite` builds cleanly, passes all automated regression and sanitizer checks, and executes every runnable example properly.
2. Integrate `csqlite` into an external C11 project and start performing zero-SQL CRUD, queries, and safe transactions without hunting through individual specs or header files.

## 2. Scope & Non-Goals
### In Scope
- Create a concise, structured usage guide at `docs/USAGE.md` (written in English per `AGENTS.md`).
- Add a prominent link to `docs/USAGE.md` in `README.md` (near the top and/or in the Usage Examples section).
- Include a 60-second verification checklist covering `make test`, `make ASAN=1 test`, `make examples`, `make ASAN=1 examples`, and running all 3 example binaries with exact expected outputs.
- Document SQLite 3.29.0 or newer and single-quoted SQL string literals.
- Provide external C11 project integration instructions (a one-line `gcc` command and a minimal consumer `Makefile` linking `build/default/libcsqlite.a`, `-I<path>/include`, and `-lsqlite3`).
- Deliver a progressive 5-minute didactic walkthrough covering:
  - Defining a C struct and declaring a `CSQLITE_MODEL`
  - Connecting implicitly (`csqlite_connect`) and auto-syncing tables (`csqlite_sync`)
  - Mini-ORM CRUD (`csqlite_create`, `csqlite_find_by_id`, `csqlite_find_all`, `csqlite_update`, `csqlite_delete_by_id`)
  - Model-bound Query Builder (`csqlite_from`, `csqlite_where_*`, `csqlite_join` / `csqlite_left_join`, `csqlite_order_by`, `csqlite_limit`, `csqlite_offset`, `csqlite_count`, `csqlite_fetch_all`)
  - Explicit nullable fields (`CSQLITE_NULLABLE`)
  - Automatic callback transactions (`csqlite_transaction`) and explicit multi-DB handles (`csqlite_open` + `_on` variants)
  - A concise Mermaid lifecycle diagram (`flowchart LR` or `flowchart TD`)
- Provide a 1-page Quick API Cheatsheet table linking directly to `include/csqlite/*.h`.
- Document ownership contracts, common pitfalls, and a `csqlite_status` troubleshooting matrix.

### Out of Scope (Non-Goals)
- Adding or modifying C library functions, public headers, or `Makefile` install targets (no changes under `include/` or `src/`).
- Auto-generated Doxygen/HTML documentation sites or translated multi-language copies (all repository docs remain in English per `AGENTS.md`).
- Exhaustive internal implementation walkthroughs (`src/sql_buf.c`, `src/stmt.c`, etc.).

## 3. Public C11 API
No C11 API symbols are added or modified by this specification.

### Documentation Deliverables & Required Structure
- **New file**: `docs/USAGE.md`, organized into these exact 6 sections:
  1. `Verify Everything Works (60 Seconds)`
  2. `Integrate csqlite Into Your C11 Project`
  3. `5-Minute Didactic Walkthrough` (Steps 1–5 + Mermaid lifecycle diagram)
  4. `Quick API Cheatsheet`
  5. `Memory Ownership, Nullability & Common Pitfalls`
  6. `Error Codes & Troubleshooting`
- **Updated file**: `README.md`, adding a direct link to `docs/USAGE.md`.

## 4. Behavior & Invariants
- **Zero-drift accuracy**: Every function signature, macro, enum value, header path, compiler flag, and `Makefile` target mentioned in `docs/USAGE.md` must match `include/csqlite/*.h` and `Makefile` verbatim.
- **Didactic, fast, objective tone**: Use short paragraphs, copy-pasteable shell commands, minimal complete C11 snippets (`#include "csqlite/csqlite.h"`), and structured tables instead of walls of prose.
- **Safe verification commands**: Commands that execute file-backed examples (`01_quickstart_orm` creates `app.db`; `03_transactions_and_multi_db` creates `ledger.db` and `analytics.db`) must explicitly note those generated `.db` files and demonstrate running them inside an isolated `/tmp` directory so users do not pollute their repository.
- **Valid Mermaid & relative links**: Mermaid blocks must use only supported diagram types (`flowchart LR` / `flowchart TD`) with quoted labels containing special characters; every relative Markdown link must resolve to an existing file in the repository.

## 5. Memory & Resource Ownership
`docs/USAGE.md` must clearly teach these library ownership invariants:
- `csqlite_connect()` pairs with `csqlite_disconnect()`; `csqlite_open()` pairs with `csqlite_close()`.
- `csqlite_from()` and all `csqlite_query_*()` constructors return heap-allocated builders that the caller must release via `csqlite_query_free()` (safe no-op on `NULL`).
- `entity`, `out_entity`, and `out_array` are caller-owned (stack or heap). Mapped `TEXT` (`char[N]`) and `BLOB` fields live inline inside the caller's struct; no heap-allocated strings or blobs are returned inside mapped structs.
- Borrowed strings returned by `csqlite_status_str()`, `csqlite_error()`, `csqlite_last_error()`, `csqlite_query_sql()`, and `csqlite_row_text()` are static or library/SQLite-owned and must **never** be freed.
- Every `csqlite_model` descriptor passed to `csqlite_from()` must outlive the returned `csqlite_query *` (typically `static const` via `CSQLITE_MODEL`).

## 6. Error Handling
`docs/USAGE.md` must include a troubleshooting matrix mapping every `csqlite_status` code from `include/csqlite/error.h` to plain-English causes and actions:

| Status Code | Typical Cause / Resolution |
| :--- | :--- |
| `CSQLITE_OK` | Operation succeeded. Note: `csqlite_find_by_id*` returns `CSQLITE_OK` with `*out_found == false` when an ID does not exist. |
| `CSQLITE_ERR_INVALID_ARG` | `NULL` required pointer, invalid model descriptor, invalid SQL identifier, unterminated `TEXT` buffer, `update*` with `< 2` columns, or non-`INT` PK passed to `*_by_id*`. Check arguments and model definition. |
| `CSQLITE_ERR_NOMEM` | Heap allocation failed. Free unused builders/handles and handle gracefully. |
| `CSQLITE_ERR_OPEN` | Failed to open database path (e.g., missing parent directory or permissions). Check filesystem path. |
| `CSQLITE_ERR_SQL` | SQL syntax/execution error or unexpected `NULL` in a `PRIMARY KEY` / `NOT NULL` column. Inspect `csqlite_error()` / `csqlite_last_error(conn)`. |
| `CSQLITE_ERR_CONSTRAINT` | `UNIQUE`, `NOT NULL`, `FOREIGN KEY`, or `CHECK` violation (foreign keys are enabled by default). Check duplicate keys or missing parent rows. |
| `CSQLITE_ERR_NOT_FOUND` | `csqlite_update*` or `csqlite_delete_by_id*` matched `0` rows. Verify the target primary key exists. |
| `CSQLITE_ERR_STATE` | Calling default-connection APIs while disconnected, closing with unfinalized statements, nested transactions, unfiltered `UPDATE`/`DELETE` without `csqlite_query_allow_unfiltered()`, or passing a raw `csqlite_query_select()` / column-mismatched query to `csqlite_fetch_all*`. |
| `CSQLITE_ERR_RANGE` | `id` or SQLite `INT` overflows `int32_t`, `TEXT` length `>= col->size`, `BLOB` length `> col->size`, or negative `LIMIT`/`OFFSET`. Widen struct buffers/fields or validate bounds. |
| `CSQLITE_ERR_IO` | Underlying filesystem or SQLite I/O error. Inspect `csqlite_error()` / `csqlite_last_error(conn)` and disk state. |
| `CSQLITE_ERR_INTERNAL` | Unexpected internal library failure. Inspect `csqlite_error()` / `csqlite_last_error(conn)` and report with a minimal reproducer. |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] **Structure & readability**: `docs/USAGE.md` exists in English, contains all 6 required sections in order, stays concise and didactic, and is linked directly from `README.md`.
- [x] **API & link accuracy**: Every documented function name, macro, enum constant, header path, `Makefile` target, and relative Markdown link matches `include/csqlite/*.h`, `Makefile`, and existing repository files verbatim.
- [x] **External consumer build & run check**: A standalone C11 program using `#include "csqlite/csqlite.h"` compiles cleanly with the exact `gcc` command documented in `docs/USAGE.md` (`-std=c11 -Wall -Wextra -Werror -Wpedantic`), links against `build/default/libcsqlite.a -lsqlite3`, executes inside `/tmp` with exit code `0`, and leaves zero stray files after cleanup.
- [x] **60-second verification commands check**: Running `make test`, `make ASAN=1 test`, `make examples`, `make ASAN=1 examples`, and executing all 3 example binaries inside `/tmp` matches the exact expected outputs documented in `docs/USAGE.md` with zero failures and zero sanitizer errors/leaks.
- [x] **Regression check**: Full test suite (`66 run, 66 passed, 0 failed`) continues to pass under `make test` and `make ASAN=1 test` with zero warnings and zero stray `.db` or temporary files in `git status`.
