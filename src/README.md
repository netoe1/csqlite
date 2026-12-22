# `src/`

C11 implementation of `libcsqlite.a`. All `<sqlite3.h>` calls are isolated inside this directory so public headers stay clean and backend-independent.

> **Important:** The root [`../Makefile`](../Makefile) builds every `*.c` file in `src/` (`$(wildcard src/*.c)`) into `libcsqlite.a`. Do **not** place scratch programs containing `main()` inside `src/`.

## Internal Architecture

```mermaid
flowchart TD
    ORM["orm.c (Mini-ORM CRUD & memcpy Mapping)"]
    SchemaDDL["schema_ddl.c (CREATE / DROP DDL)"]
    Schema["schema.c (Model Validation)"]
    QSelect["query_select.c (SELECT & Row Accessors)"]
    QWrite["query_write.c (INSERT / UPDATE / DELETE)"]
    QInt["query_internal.h (Shared csqlite_query)"]
    Stmt["stmt.h / stmt.c (Prepared Execution)"]
    SqlBuf["sql_buf.h / sql_buf.c (Dynamic SQL & Escaping)"]
    Val["value.c (csqlite_value Constructors)"]
    Conn["connection.c (sqlite3* & Transactions)"]
    Int["internal.h (Private Connection Access)"]
    Err["error.c (csqlite_status_str)"]
    SQLite["libsqlite3"]

    ORM --> QInt
    ORM --> QSelect
    ORM --> QWrite
    ORM --> Schema
    ORM --> SqlBuf
    SchemaDDL --> Schema
    SchemaDDL --> SqlBuf
    SchemaDDL --> Stmt
    Schema --> SqlBuf
    QSelect --> QInt
    QWrite --> QInt
    QInt --> SqlBuf
    QInt --> Stmt
    Stmt --> Conn
    Stmt --> Int
    Stmt --> Val
    Conn --> Int
    Conn --> Err
    Conn --> SQLite
    Stmt --> SQLite
```

## File Index

### Public Layer Implementations
| File | Responsibility |
| :--- | :--- |
| [`error.c`](error.c) | Maps `csqlite_status` values to static human-readable English strings. |
| [`connection.c`](connection.c) | Manages `sqlite3*` lifecycle, implicit default connection state, `PRAGMA foreign_keys = ON`, SQLite error mapping, and explicit/callback transactions. |
| [`value.c`](value.c) | Constructors for typed `csqlite_value` structs (`NULL`, `INT`, `REAL`, `TEXT`, `BLOB`). |
| [`query_select.c`](query_select.c) | Shared `csqlite_query` allocation/cleanup, `SELECT` SQL caching, `JOIN`/`WHERE`/`ORDER BY`/`LIMIT`/`OFFSET`, `COUNT(*)`, and `csqlite_row` accessors. |
| [`query_write.c`](query_write.c) | `INSERT`, `UPDATE`, and `DELETE` builders, `SET`/`VALUES` assembly, unfiltered write guard, and `csqlite_query_exec*()`. |
| [`schema.c`](schema.c) | Validates `csqlite_model` descriptors (names, case-insensitive duplicates, single PK, types, sizes, struct bounds, FKs, null offsets) and lookup helpers. |
| [`schema_ddl.c`](schema_ddl.c) | Formats and executes `CREATE TABLE IF NOT EXISTS` and `DROP TABLE IF EXISTS` DDL (`csqlite_sync*`, `csqlite_drop_table*`). |
| [`orm.c`](orm.c) | Bidirectional UB-safe `memcpy` struct/row mapping, `csqlite_from()`, model-aware joins, `csqlite_fetch_all*()`, and high-level CRUD operations. |

### Private Internal Helpers (Not Installed Publicly)
| File | Responsibility |
| :--- | :--- |
| [`internal.h`](internal.h) | Exposes `struct csqlite_conn` internals (`sqlite3 *db`) and SQLite-to-`csqlite_status` mapping exclusively within `src/`. |
| [`sql_buf.h`](sql_buf.h), [`sql_buf.c`](sql_buf.c) | Safe growable SQL string buffer, strict ASCII identifier validation, and double-quote escaping (`"table"."column"`). |
| [`stmt.h`](stmt.h), [`stmt.c`](stmt.c) | Deep-copied `csqlite_param_list` storage and deterministic `sqlite3_prepare_v2` / `sqlite3_bind_*` / `sqlite3_step` / `sqlite3_finalize` execution. |
| [`query_internal.h`](query_internal.h) | Internal `struct csqlite_query` layout shared across `query_select.c`, `query_write.c`, and `orm.c`. |

## Key Safety Conventions
- Compiles cleanly under `-std=c11 -Wall -Wextra -Werror -Wpedantic`.
- Library code never calls `exit()`, `abort()`, `printf()`, or `fprintf()`.
- All user values are bound via `sqlite3_bind_*`; identifiers are validated and double-quoted.
- Struct field reads/writes in `orm.c` always use `memcpy` for strict-aliasing and alignment safety.
