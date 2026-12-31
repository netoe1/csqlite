# `csqlite` Usage & Verification Guide

A fast, practical guide to verify that `csqlite` works properly, link it into your own C11 project, and start building zero-SQL applications in minutes.

---

## 1. Verify Everything Works (60 Seconds)

Prerequisites: `gcc` or `clang` (C11), GNU `make`, and SQLite 3.29.0 or newer with `libsqlite3-dev` (`sudo apt install libsqlite3-dev` on Debian/Ubuntu).

From the repository root, run the full regression suite and build all examples in both default and AddressSanitizer/UndefinedBehaviorSanitizer modes:

```bash
make test
make ASAN=1 test
make examples
make ASAN=1 examples
```

Expected test summary (for both `make test` and `make ASAN=1 test`):

```text
SUCCESS [./build/default/test_runner] summary: 66 run, 66 passed, 0 failed
SUCCESS [./build/asan/test_runner] summary: 66 run, 66 passed, 0 failed
```

Run the compiled examples inside a temporary directory so generated `.db` files do not stay in the repository (`01_quickstart_orm` creates `app.db`, `03_transactions_and_multi_db` creates `ledger.db` and `analytics.db`, and `02_query_builder` runs in `":memory:"`):

```bash
CSQLITE_ROOT="$(pwd)"
mkdir -p /tmp/csqlite_verify
(cd /tmp/csqlite_verify && \
  "$CSQLITE_ROOT/build/asan/examples/01_quickstart_orm" && \
  "$CSQLITE_ROOT/build/asan/examples/02_query_builder" && \
  "$CSQLITE_ROOT/build/asan/examples/03_transactions_and_multi_db")
rm -rf /tmp/csqlite_verify
```

Expected output (zero ASan/UBSan warnings or leaks):

```text
Created user id=1 (Alice)
Found: Alice <alice@example.com>, age=28
Updated Alice to age=29
Deleted user id=1
Adult @example.com users (1):
  - Alice (28)
Total adult users: 2
Posts by Alice: 1
Transfer of 30 committed automatically.
Insufficient funds: transaction rolled back automatically.
```

---

## 2. Integrate csqlite Into Your C11 Project

### A. Build the static library

```bash
make
# Produces: build/default/libcsqlite.a
```

### B. One-line `gcc` compile & link

Include the single umbrella header `#include "csqlite/csqlite.h"` in your code and link `libcsqlite.a` plus `-lsqlite3`:

```bash
gcc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -I/path/to/csqlite/include \
    app.c /path/to/csqlite/build/default/libcsqlite.a \
    -lsqlite3 -o app
```

### C. Minimal consumer `Makefile`

```makefile
CC          ?= gcc
CSQLITE_DIR ?= ../csqlite
CFLAGS      := -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -I$(CSQLITE_DIR)/include
LDLIBS      := $(CSQLITE_DIR)/build/default/libcsqlite.a -lsqlite3

app: app.c $(CSQLITE_DIR)/build/default/libcsqlite.a
	$(CC) $(CFLAGS) app.c $(LDLIBS) -o $@
```

---

## 3. 5-Minute Didactic Walkthrough

Typical application lifecycle:

```mermaid
flowchart LR
    Model["1. Define Struct & CSQLITE_MODEL"] --> Connect["2. csqlite_connect & csqlite_sync"]
    Connect --> Work["3. CRUD / csqlite_from Queries"]
    Work --> Tx["4. csqlite_transaction (optional)"]
    Tx --> Close["5. csqlite_disconnect"]
```

### Step 1 — Include & Declare a Model

Map plain C structs to SQLite tables once using `CSQLITE_MODEL`. Fixed `char[N]` buffers store text inline without heap allocation; optional nullable fields pair with a `bool` flag via `CSQLITE_NULLABLE`.

```c
#include "csqlite/csqlite.h"

typedef struct user {
    int64_t id;
    char name[64];
    char email[128];
    int32_t age;
    double score;
    char bio[64];
    bool bio_is_null;
} User;

CSQLITE_MODEL(User, "users",
    CSQLITE_PK(User, id),
    CSQLITE_TEXT(User, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(User, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(User, age, CSQLITE_NOT_NULL),
    CSQLITE_REAL(User, score, 0),
    CSQLITE_NULLABLE(User, bio, bio_is_null, CSQLITE_COL_TEXT, 0)
);
```

Related models link with `CSQLITE_FK(Post, user_id, User, id, CSQLITE_NOT_NULL)` and binary arrays map with `CSQLITE_BLOB(Struct, field, flags)`.

### Step 2 — Connect & Auto-Sync Schema

Open the default connection (`PRAGMA foreign_keys = ON` is enabled automatically) and create missing tables idempotently:

```c
csqlite_status st = csqlite_connect("app.db"); /* or ":memory:" */
if (st != CSQLITE_OK) {
    fprintf(stderr, "connect: %s\n", csqlite_status_str(st));
    return 1;
}

st = csqlite_sync(&User_model); /* CREATE TABLE IF NOT EXISTS ... */
if (st != CSQLITE_OK) {
    fprintf(stderr, "sync: %s (%s)\n", csqlite_status_str(st), csqlite_error());
    csqlite_disconnect();
    return 1;
}
```

### Step 3 — Zero-SQL Mini-ORM CRUD

```c
/* Create: inserts row and writes generated AUTOINCREMENT id into alice.id */
User alice = {
    .name = "Alice",
    .email = "alice@example.com",
    .age = 28,
    .score = 9.5,
    .bio_is_null = true
};
csqlite_create(&User_model, &alice);

/* Read by primary key: miss returns CSQLITE_OK with exists == false */
User found = {0};
bool exists = false;
csqlite_find_by_id(&User_model, alice.id, &found, &exists);

/* Read all ordered by PK ascending */
User all[32] = {0};
size_t count = 0;
csqlite_find_all(&User_model, all, 32, &count);

/* Update all non-PK columns matching found.id */
found.age = 29;
found.bio_is_null = false;
snprintf(found.bio, sizeof(found.bio), "Systems developer");
csqlite_update(&User_model, &found);

/* Delete by primary key (returns CSQLITE_ERR_NOT_FOUND if absent) */
csqlite_delete_by_id(&User_model, found.id);
```

### Step 4 — Filtered Queries, Pagination & Joins

User values are always bound with `?` placeholders — never interpolated into SQL strings.

```c
User matches[16] = {0};
size_t count = 0;

csqlite_query *q = csqlite_from(&User_model);
csqlite_where_gte(q, "age", csqlite_int(18));
csqlite_and_where_like(q, "email", csqlite_text("%@example.com"));
csqlite_order_by(q, "name", CSQLITE_ASC);
csqlite_limit(q, 16);
csqlite_offset(q, 0);

csqlite_fetch_all(q, matches, 16, &count);

/* Count matches without loading structs */
int64_t total = 0;
csqlite_count(q, &total);

csqlite_query_free(q);
```

Join related models cleanly (use `csqlite_join` for `INNER JOIN` or `csqlite_left_join` for `LEFT JOIN`):

```c
csqlite_query *jq = csqlite_from(&Post_model);
csqlite_join(jq, &User_model, "posts.user_id", "users.id");
csqlite_where_eq(jq, "users.email", csqlite_text("alice@example.com"));
csqlite_fetch_all(jq, alice_posts, 16, &post_count);
csqlite_query_free(jq);
```

### Step 5 — Automatic Transactions & Multiple Databases

Callbacks borrow the connection. Closing it or issuing transaction-control APIs or SQL inside the callback returns `CSQLITE_ERR_STATE`. Further SQL after an automatic rollback is rejected. If commit fails, the helper attempts rollback while the transaction remains active and preserves the commit status and error message when allocation permits.

Wrap multi-step writes in `csqlite_transaction()`: returning `CSQLITE_OK` commits automatically; returning any error rolls back all changes cleanly.

```c
static csqlite_status transfer(csqlite_conn *conn, void *raw_ctx) {
    /* Use *_on(conn, ...) inside the callback. */
    if (/* validation fails */ 0) {
        return CSQLITE_ERR_RANGE; /* Triggers automatic ROLLBACK */
    }
    return CSQLITE_OK; /* Triggers automatic COMMIT */
}

csqlite_status st = csqlite_transaction(transfer, &ctx);
```

Need a second database open simultaneously? Open an explicit handle and pass it to the `_on` variants:

```c
csqlite_conn *analytics = NULL;
if (csqlite_open("analytics.db", &analytics) == CSQLITE_OK) {
    csqlite_sync_on(analytics, &AuditEvent_model);
    csqlite_transaction_on(analytics, record_audit_batch, &ctx);
    csqlite_close(analytics);
}
```

Always close the default session before exiting:

```c
csqlite_disconnect();
```

---

## 4. Quick API Cheatsheet

Include [`../include/csqlite/csqlite.h`](../include/csqlite/csqlite.h) to pull in every header below without `<sqlite3.h>`.

| Layer | Key Functions / Macros | Header |
| :--- | :--- | :--- |
| **Connection** | `csqlite_connect`, `csqlite_disconnect`, `csqlite_default_conn`, `csqlite_error`, `csqlite_open`, `csqlite_close`, `csqlite_last_error`, `csqlite_exec`, `csqlite_last_insert_rowid`, `csqlite_changes` | [`connection.h`](../include/csqlite/connection.h) |
| **Transactions** | `csqlite_transaction`, `csqlite_transaction_on`, `csqlite_begin`, `csqlite_commit`, `csqlite_rollback`, `csqlite_in_transaction` | [`connection.h`](../include/csqlite/connection.h) |
| **Schema & DDL** | `CSQLITE_MODEL`, `CSQLITE_PK`, `CSQLITE_INT`, `CSQLITE_REAL`, `CSQLITE_TEXT`, `CSQLITE_BLOB`, `CSQLITE_FK`, `CSQLITE_NULLABLE`, `csqlite_model_validate`, `csqlite_model_pk`, `csqlite_model_find_col`, `csqlite_col_type_sql`, `csqlite_schema_create_sql`, `csqlite_sync`, `csqlite_sync_on`, `csqlite_drop_table`, `csqlite_drop_table_on` | [`schema.h`](../include/csqlite/schema.h) |
| **Mini-ORM CRUD** | `csqlite_create`, `csqlite_create_on`, `csqlite_find_by_id`, `csqlite_find_by_id_on`, `csqlite_find_all`, `csqlite_find_all_on`, `csqlite_update`, `csqlite_update_on`, `csqlite_delete_by_id`, `csqlite_delete_by_id_on`, `csqlite_from`, `csqlite_join`, `csqlite_left_join`, `csqlite_fetch_all`, `csqlite_fetch_all_on` | [`orm.h`](../include/csqlite/orm.h) |
| **Query Builder** | `csqlite_query_select`, `csqlite_query_insert`, `csqlite_query_update`, `csqlite_query_delete`, `csqlite_query_set`, `csqlite_query_allow_unfiltered`, `csqlite_query_column`, `csqlite_query_join`, `csqlite_query_where`, `csqlite_query_and_where`, `csqlite_query_or_where`, `csqlite_where_eq`/`neq`/`lt`/`lte`/`gt`/`gte`/`like`/`is_null`/`is_not_null`, `csqlite_and_where_like`, `csqlite_order_by`, `csqlite_limit`, `csqlite_offset`, `csqlite_query_sql`, `csqlite_query_param_count`, `csqlite_query_status`, `csqlite_query_each`, `csqlite_query_each_on`, `csqlite_count`, `csqlite_count_on`, `csqlite_query_exec`, `csqlite_query_exec_on`, `csqlite_query_free`, `csqlite_row_*` | [`query.h`](../include/csqlite/query.h) |
| **Values & Errors** | `csqlite_null`, `csqlite_int`, `csqlite_real`, `csqlite_text`, `csqlite_blob`, `csqlite_status`, `csqlite_status_str` | [`value.h`](../include/csqlite/value.h), [`error.h`](../include/csqlite/error.h) |

Complete runnable programs:
- [`examples/01_quickstart_orm.c`](examples/01_quickstart_orm.c) — models, sync, and CRUD
- [`examples/02_query_builder.c`](examples/02_query_builder.c) — filtering, sorting, pagination, counting, and joins
- [`examples/03_transactions_and_multi_db.c`](examples/03_transactions_and_multi_db.c) — automatic commit/rollback and dual databases

---

## 5. Memory Ownership, Nullability & Common Pitfalls

### Ownership Rules
- **Connections**: pair `csqlite_connect()` with `csqlite_disconnect()`, and `csqlite_open()` with `csqlite_close()`. Closing a `NULL` handle or disconnecting twice is a safe no-op.
- **Queries**: every handle returned by `csqlite_from()` or `csqlite_query_*()` is heap-allocated and must be released with `csqlite_query_free()` (safe no-op on `NULL`).
- **Models & Structs**: `entity`, `out_entity`, and `out_array` are always caller-owned (stack or heap). `TEXT` (`char[N]`) and `BLOB` fields live inline inside your struct — no heap strings are returned. Every `csqlite_model` passed to `csqlite_from()` must outlive the query (`static const` via `CSQLITE_MODEL` guarantees this).
- **Borrowed Strings**: never free pointers returned by `csqlite_status_str()`, `csqlite_error()`, `csqlite_last_error()`, `csqlite_query_sql()`, or `csqlite_row_text()`.

### Common Pitfalls
- **NUL-terminated `TEXT` fields**: every `char[N]` field passed to `csqlite_create*` or `csqlite_update*` must contain a `'\0'` within `N` bytes (or return `CSQLITE_ERR_INVALID_ARG`). Always zero-initialize structs (`= {0}`).
- Use single quotes for SQL string literals in `csqlite_exec()`. Double quotes are reserved for identifiers.
- Model fields and null indicators must occupy disjoint byte ranges. Provide at least `model->struct_size` bytes per entity.
- **Strict model mapping and assignments**: the SQLite storage class must match the model type on read. NaN parameters fail with `CSQLITE_ERR_RANGE`; duplicate assignments fail with `CSQLITE_ERR_INVALID_ARG`. Invalid execution arguments do not poison a healthy builder. Generated primary keys include `NOT NULL`.
- **Buffer sizing on read**: if a SQLite `TEXT` string has `len >= sizeof(field)` or a `BLOB` exceeds `sizeof(field)`, reading fails with `CSQLITE_ERR_RANGE`.
- **Missing row semantics**: `csqlite_find_by_id*` returns `CSQLITE_OK` with `*out_found == false` when absent; `csqlite_create*`, `csqlite_update*` and `csqlite_delete_by_id*` return `CSQLITE_ERR_NOT_FOUND` when no row is affected.
- **Nullability**: for `CSQLITE_NULLABLE(Struct, field, is_null_field, col_type, col_flags)`, set `is_null_field = true` to store SQL `NULL` and check `is_null_field` after reads (do not combine with `CSQLITE_PRIMARY_KEY` or `CSQLITE_NOT_NULL`).
- **Unfiltered write guard**: raw `UPDATE`/`DELETE` builders reject execution without a `WHERE` clause (`CSQLITE_ERR_STATE`) unless you explicitly call `csqlite_query_allow_unfiltered(q)`.

---

## 6. Error Codes & Troubleshooting

Always inspect `csqlite_status_str(st)` together with `csqlite_error()` (default connection) or `csqlite_last_error(conn)` (explicit handle).

| Status Code | Typical Cause / Resolution |
| :--- | :--- |
| `CSQLITE_OK` | Operation succeeded. Note: `csqlite_find_by_id*` returns `CSQLITE_OK` with `*out_found == false` when an ID does not exist. |
| `CSQLITE_ERR_INVALID_ARG` | `NULL` required pointer, invalid model descriptor, invalid SQL identifier, unterminated `TEXT` buffer, `update*` with `< 2` columns, or non-`INT` PK passed to `*_by_id*`. Check arguments and model definition. |
| `CSQLITE_ERR_NOMEM` | Heap allocation failed. Free unused builders/handles and handle gracefully. |
| `CSQLITE_ERR_OPEN` | Failed to open database path (e.g., missing parent directory or permissions). Check filesystem path. |
| `CSQLITE_ERR_SQL` | SQL syntax/execution error, incompatible model storage class, or unexpected `NULL` in a `PRIMARY KEY` / `NOT NULL` column. Inspect `csqlite_error()` / `csqlite_last_error(conn)`. |
| `CSQLITE_ERR_CONSTRAINT` | `UNIQUE`, `NOT NULL`, `FOREIGN KEY`, or `CHECK` violation (foreign keys are enabled by default). Check duplicate keys or missing parent rows. |
| `CSQLITE_ERR_NOT_FOUND` | `csqlite_create*`, `csqlite_update*` or `csqlite_delete_by_id*` affected `0` rows. Verify the target primary key exists. |
| `CSQLITE_ERR_STATE` | Calling default-connection APIs while disconnected, closing with unfinalized statements, nested transactions, unfiltered `UPDATE`/`DELETE` without `csqlite_query_allow_unfiltered()`, or passing a raw `csqlite_query_select()` / column-mismatched query to `csqlite_fetch_all*`. |
| `CSQLITE_ERR_RANGE` | `id` or SQLite `INT` overflows `int32_t`, float overflow, NaN parameter, embedded NUL in `TEXT`, `TEXT` length `>= col->size`, `BLOB` length `> col->size`, or negative `LIMIT`/`OFFSET`. Widen struct buffers/fields or validate bounds. |
| `CSQLITE_ERR_IO` | Underlying filesystem or SQLite I/O error. Inspect `csqlite_error()` / `csqlite_last_error(conn)` and disk state. |
| `CSQLITE_ERR_INTERNAL` | Unexpected internal library failure. Inspect `csqlite_error()` / `csqlite_last_error(conn)` and report with a minimal reproducer. |
