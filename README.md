# csqlite

`csqlite` is a lightweight **mini-ORM and SQL query builder** written in **C11** on top of `libsqlite3`.

Its goal is to let C developers work with SQLite **without writing raw SQL or boilerplate**: define a C struct, declare a model once, and let `csqlite` handle connection management, schema syncing, parameterized queries, struct mapping, and automatic transactions — with zero SQL injection by construction and strict memory safety.

> New to `csqlite`? Read the **[Usage & Verification Guide](docs/USAGE.md)** to verify your setup in 60 seconds and integrate `csqlite` into your C11 project.

## Architecture

The library is organized into four cleanly separated layers:

```mermaid
flowchart TD
    App["User C Application"]
    ORM["Layer 4: Mini-ORM (CRUD & Struct Mapping)"]
    Schema["Layer 3: Schema & Metadata (CSQLITE_MODEL & Auto-Sync)"]
    QB["Layer 2: Query Builder (Zero-SQL Fluent Filters)"]
    Conn["Layer 1: Connection & Transactions (Default + Explicit Handles)"]
    Err["Core: Error Handling (csqlite_status)"]
    SQLite["libsqlite3 (SQLite C Engine)"]

    App --> ORM
    App --> QB
    App --> Conn
    ORM --> Schema
    ORM --> QB
    Schema --> QB
    QB --> Conn
    ORM --> Err
    QB --> Err
    Conn --> Err
    Conn --> SQLite
```

1. **Error & Connection Layer** — Unified `csqlite_status` error codes, an ergonomic implicit default connection (`csqlite_connect` / `csqlite_disconnect`) plus optional explicit multi-DB handles (`csqlite_open` / `csqlite_close`), and automatic callback transactions (`csqlite_transaction`).
2. **Query Builder Layer** — Composable, parameterized SQL construction (`from`, `where`, `join`, `order_by`, `limit`, `offset`, `fetch_all`) backed by prepared statements (`sqlite3_prepare_v2` / `sqlite3_bind_*`).
3. **Schema & Metadata Layer** — Declarative `CSQLITE_MODEL` descriptors mapping C struct fields (`offsetof`) to SQLite columns and generating DDL automatically (`csqlite_sync`).
4. **Mini-ORM Layer** — High-level zero-SQL CRUD (`csqlite_create`, `csqlite_find_by_id`, `csqlite_update`, `csqlite_delete_by_id`) built directly on top of the Query Builder and Schema layers.

## Safe Query & ORM Execution Flow

User values are **never** interpolated into SQL strings. Every query separates SQL structure from bound parameters and guarantees deterministic resource cleanup:

```mermaid
sequenceDiagram
    participant App as User Application
    participant ORM as Mini-ORM / Query Builder
    participant Conn as Connection Layer
    participant DB as libsqlite3

    App->>ORM: Call csqlite_create / csqlite_from + where
    ORM->>ORM: Validate identifiers & emit "?" placeholders
    ORM->>Conn: Execute SQL + typed parameter list
    Conn->>DB: sqlite3_prepare_v2(sql)
    Conn->>DB: sqlite3_bind_*(values)
    loop For each result row
        Conn->>DB: sqlite3_step(stmt)
        DB-->>Conn: Row data
        Conn-->>ORM: Map columns to C struct
    end
    Conn->>DB: sqlite3_finalize(stmt)
    ORM-->>App: Return csqlite_status
```

## Prerequisites

- **Compiler**: `gcc` or `clang` with C11 support
- **Build tool**: GNU `make`
- **Dependency**: SQLite 3.29.0 or newer, including the `libsqlite3` development package (e.g., `sudo apt install libsqlite3-dev` on Debian/Ubuntu)

## Build & Test

All builds compile with strict flags: `-std=c11 -Wall -Wextra -Werror -Wpedantic`.

```bash
# Build the static library (build/default/libcsqlite.a)
make

# Build and run the full automated regression test suite
make test

# Run the regression suite with AddressSanitizer and UndefinedBehaviorSanitizer
make ASAN=1 test

# Build all runnable usage examples (build/default/examples/*)
make examples

# Remove all generated build artifacts
make clean
```

## Usage Examples

The examples below use the implemented high-level API (zero raw SQL, default connection with optional explicit handles, and automatic transactions). See the **[Usage & Verification Guide](docs/USAGE.md)** for a step-by-step walkthrough and integration instructions, or browse the runnable source files in [`docs/examples/`](docs/examples/README.md) (built with `make examples`).

### 1. Quickstart: Models & Mini-ORM CRUD

Full example: [`docs/examples/01_quickstart_orm.c`](docs/examples/01_quickstart_orm.c)

```c
#include "csqlite/csqlite.h"

typedef struct user {
    int64_t id;
    char name[64];
    char email[128];
    int age;
} User;

CSQLITE_MODEL(User, "users",
    CSQLITE_PK(User, id),
    CSQLITE_TEXT(User, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(User, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(User, age, CSQLITE_NOT_NULL)
);

int main(void) {
    csqlite_connect("app.db");
    csqlite_sync(&User_model); /* Creates table if missing */

    User alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    csqlite_create(&User_model, &alice); /* Populates alice.id */

    User found = {0};
    bool exists = false;
    csqlite_find_by_id(&User_model, alice.id, &found, &exists);

    found.age = 29;
    csqlite_update(&User_model, &found);
    csqlite_delete_by_id(&User_model, found.id);

    csqlite_disconnect();
    return 0;
}
```

### 2. Query Builder (Zero Raw SQL)

Full example: [`docs/examples/02_query_builder.c`](docs/examples/02_query_builder.c)

```c
User matches[16] = {0};
size_t count = 0;

csqlite_query *q = csqlite_from(&User_model);
csqlite_where_gte(q, "age", csqlite_int(18));
csqlite_and_where_like(q, "email", csqlite_text("%@example.com"));
csqlite_order_by(q, "name", CSQLITE_ASC);
csqlite_limit(q, 16);

csqlite_fetch_all(q, matches, 16, &count);
csqlite_query_free(q);
```

### 3. Automatic Transactions & Multiple Databases

Full example: [`docs/examples/03_transactions_and_multi_db.c`](docs/examples/03_transactions_and_multi_db.c)

```c
/* Returns CSQLITE_OK -> auto-commits; returns any error -> auto-rolls back. */
csqlite_status st = csqlite_transaction(transfer_funds, &ctx);

/* Need a second database open at the same time? Use an explicit handle: */
csqlite_conn *analytics = NULL;
if (csqlite_open("analytics.db", &analytics) == CSQLITE_OK) {
    csqlite_sync_on(analytics, &AuditEvent_model);
    csqlite_transaction_on(analytics, record_audit_batch, &ctx);
    csqlite_close(analytics);
}
```

## Implementation Status

`csqlite` is developed incrementally under Spec-Driven Development (`specs/`):

| Phase | Scope | Status |
| :--- | :--- | :--- |
| **Phase 0** | Build system (`Makefile`), test harness + `console-logger`, `csqlite_status` | Done |
| **Phase 1** | Default (`csqlite_connect`) & explicit (`csqlite_open`) connections, explicit & callback transactions (`csqlite_transaction`) | Done |
| **Phase 2** | Query Builder (`sql_buf`, typed `csqlite_value` & prepared statements, `SELECT`/`INSERT`/`UPDATE`/`DELETE` builders) | Done |
| **Phase 3** | Declarative `CSQLITE_MODEL` schema descriptors & `csqlite_sync` DDL | Done |
| **Phase 4** | Mini-ORM CRUD & struct mapping (`csqlite_create`, `find_by_id`, `update`, `delete_by_id`) | Done |

## Directory Layout

```text
.
├── include/
│   ├── csqlite/           # Public library headers
│   └── console-logger/    # Portable console logger used in the test suite
├── src/                   # C11 library implementation
├── tests/                 # Automated unit & regression test suite (:memory: DBs)
├── specs/                 # Specific feature specifications (Spec-Driven Development)
├── docs/
│   ├── USAGE.md           # Didactic usage guide, cheatsheet, and verification steps
│   └── examples/          # Runnable high-level API usage examples (zero raw SQL)
├── .agents/rules/         # Repository coding, SDD, testing, and commit rules
├── Makefile               # Build and test system
├── AGENTS.md              # Repository-wide engineering guidelines
├── CONTRIBUTING.md        # Contribution workflow and checklist
└── LICENSE                # GNU General Public License v3.0
```

## Engineering Methodology

`csqlite` follows **Spec-Driven Development (SDD)** combined with **Automated Regression Testing**:

```mermaid
flowchart LR
    Ctx["1. Read Repo Context"] --> Spec["2. Draft Specific Spec (specs/TEMPLATE.md)"]
    Spec --> Tests["3. Write Regression Tests (tests/ :memory:)"]
    Tests --> Impl["4. Simple & Safe C11 Implementation (src/)"]
    Impl --> Gate{"5. make test & ASAN=1 pass?"}
    Gate -- "No" --> Impl
    Gate -- "Yes" --> Commit["6. Atomic Commit per File"]
```

- **Spec-Driven Development (SDD)**: Every feature starts with a concrete specification under `specs/` following [`specs/TEMPLATE.md`](specs/TEMPLATE.md).
- **Automated Regression Testing**: Every feature and bug fix includes automated tests in `tests/` using in-memory SQLite databases (`":memory:"`). A feature is only considered complete when `make test` and `make ASAN=1 test` pass 100%.
- **Simplicity & Safety First**: Clean, straightforward, and maintainable C11 code is preferred over complex abstractions. Library code never calls `exit()` or writes directly to `stdout`/`stderr`.

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md) for the full contribution workflow, coding conventions, and commit message format (`<type> - <short message>`).

## License

`csqlite` is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [`LICENSE`](LICENSE) for the full text, including explicit patent grant and patent retaliation protections (Section 11).

The test suite uses `console-logger` (located in `include/console-logger/`), governed by its own license in [`include/console-logger/LICENSE`](include/console-logger/LICENSE).
