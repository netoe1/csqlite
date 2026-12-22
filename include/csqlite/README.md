# `include/csqlite/`

Public C11 API headers exposed by `csqlite`. None of these headers include `<sqlite3.h>`, so consumer applications only depend on the standard C11 library headers and `libcsqlite.a` (linked with `-lsqlite3`).

## Header Layering

```mermaid
flowchart TD
    Umbrella["csqlite.h (Umbrella Header)"]
    ORM["orm.h (Mini-ORM CRUD)"]
    Schema["schema.h (CSQLITE_MODEL & DDL)"]
    Query["query.h (Query Builder & Row)"]
    Conn["connection.h (Connections & Tx)"]
    Value["value.h (Typed Parameters)"]
    Error["error.h (csqlite_status)"]

    Umbrella --> ORM
    Umbrella --> Schema
    Umbrella --> Query
    Umbrella --> Conn
    Umbrella --> Value
    Umbrella --> Error
    ORM --> Schema
    ORM --> Query
    ORM --> Conn
    ORM --> Error
    Schema --> Conn
    Schema --> Error
    Query --> Conn
    Query --> Value
    Query --> Error
    Conn --> Error
```

## Headers Index

| Header | Role | Spec |
| :--- | :--- | :--- |
| [`csqlite.h`](csqlite.h) | Convenience umbrella header including every public header below. | [Spec 010](../../specs/010-orm-crud.md) |
| [`error.h`](error.h) | Unified `csqlite_status` enum (`CSQLITE_OK == 0`) and `csqlite_status_str()`. | [Spec 001](../../specs/001-error-handling.md) |
| [`connection.h`](connection.h) | Implicit default connection (`csqlite_connect` / `csqlite_disconnect`), explicit handles (`csqlite_open` / `csqlite_close`), error reporting, and callback/explicit transactions (`csqlite_transaction`, `csqlite_begin` / `csqlite_commit` / `csqlite_rollback`). | [Spec 002](../../specs/002-connection.md), [Spec 003](../../specs/003-transactions.md) |
| [`value.h`](value.h) | Tagged `csqlite_value` union and constructors (`csqlite_null`, `csqlite_int`, `csqlite_real`, `csqlite_text`, `csqlite_blob`). | [Spec 005](../../specs/005-params-and-execution.md) |
| [`query.h`](query.h) | Opaque `csqlite_query` builder (`SELECT`, `INSERT`, `UPDATE`, `DELETE`), fluent `WHERE` helpers, `JOIN`, `ORDER BY`, `LIMIT`/`OFFSET`, `COUNT(*)`, and read-only `csqlite_row` accessors. | [Spec 006](../../specs/006-query-select.md), [Spec 007](../../specs/007-query-write.md) |
| [`schema.h`](schema.h) | Declarative `CSQLITE_MODEL` / `CSQLITE_PK` / `CSQLITE_FK` / `CSQLITE_NULLABLE` macros, metadata validation, and automatic DDL (`csqlite_sync`, `csqlite_drop_table`). | [Spec 008](../../specs/008-schema.md), [Spec 009](../../specs/009-schema-ddl.md) |
| [`orm.h`](orm.h) | High-level zero-SQL CRUD (`csqlite_create*`, `csqlite_find_by_id*`, `csqlite_find_all*`, `csqlite_update*`, `csqlite_delete_by_id*`) and model-bound queries (`csqlite_from`, `csqlite_join`, `csqlite_left_join`, `csqlite_fetch_all*`). | [Spec 010](../../specs/010-orm-crud.md) |

For a quick walkthrough and usage cheatsheet, see [`../../docs/USAGE.md`](../../docs/USAGE.md).
