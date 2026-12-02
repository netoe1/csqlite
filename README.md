# csqlite

`csqlite` is a lightweight **mini-ORM and SQL query builder** written in **C11** on top of `libsqlite3`.

Its goal is to provide a simple, safe, readable, and efficient C API for database connections, parameterized query construction, declarative table schemas, and mapping SQLite rows to C structs — with zero SQL injection by construction and strict memory safety.

## Architecture

The library is organized into four cleanly separated layers:

```mermaid
flowchart TD
    App["User C Application"]
    ORM["Layer 4: Mini-ORM (CRUD & Struct Mapping)"]
    Schema["Layer 3: Schema & Metadata (Table/Column Descriptors)"]
    QB["Layer 2: Query Builder (Parameterized SQL)"]
    Conn["Layer 1: Connection & Transactions (sqlite3* Lifecycle)"]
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

1. **Error & Connection Layer** — Unified `csqlite_status` error codes, `sqlite3*` lifecycle management, and explicit transactions (`begin`, `commit`, `rollback`).
2. **Query Builder Layer** — Composable, parameterized SQL construction (`SELECT`, `INSERT`, `UPDATE`, `DELETE`, `WHERE`, `JOIN`, `ORDER BY`, `LIMIT`) backed by prepared statements (`sqlite3_prepare_v2` / `sqlite3_bind_*`).
3. **Schema & Metadata Layer** — Declarative table and column descriptors mapping C struct fields (`offsetof`) to SQLite columns and generating DDL (`CREATE TABLE IF NOT EXISTS`, `DROP TABLE`).
4. **Mini-ORM Layer** — High-level CRUD operations built directly on top of the Query Builder and Schema layers.

## Safe Query & ORM Execution Flow

User values are **never** interpolated into SQL strings. Every query separates SQL structure from bound parameters and guarantees deterministic resource cleanup:

```mermaid
sequenceDiagram
    participant App as User Application
    participant ORM as Mini-ORM / Query Builder
    participant Conn as Connection Layer
    participant DB as libsqlite3

    App->>ORM: Build query or call ORM CRUD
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
- **Dependency**: `libsqlite3` development package (e.g., `sudo apt install libsqlite3-dev` on Debian/Ubuntu)

## Build & Test

All builds compile with strict flags: `-std=c11 -Wall -Wextra -Werror -Wpedantic`.

```bash
# Build the static library (build/default/libcsqlite.a)
make

# Build and run the full automated regression test suite
make test

# Run the regression suite with AddressSanitizer and UndefinedBehaviorSanitizer
make ASAN=1 test

# Remove all generated build artifacts
make clean
```

## Directory Layout

```text
.
├── include/
│   ├── csqlite/           # Public library headers
│   └── console-logger/    # Portable console logger used in the test suite
├── src/                   # C11 library implementation
├── tests/                 # Automated unit & regression test suite (:memory: DBs)
├── specs/                 # Specific feature specifications (Spec-Driven Development)
├── examples/              # Runnable usage examples (planned)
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
