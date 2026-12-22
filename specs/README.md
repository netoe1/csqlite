# `specs/`

Feature and documentation specifications following **Spec-Driven Development (SDD)**. Every new feature starts as a concrete specification based on [`TEMPLATE.md`](TEMPLATE.md) before implementation begins.

## SDD Workflow

```mermaid
flowchart LR
    Draft["1. Draft Spec (TEMPLATE.md)"] --> Review["2. Review & Approve"]
    Review --> Tests["3. Regression Tests (tests/)"]
    Tests --> Impl["4. C11 Implementation (src/)"]
    Impl --> Gate{"5. make test & ASAN=1 pass?"}
    Gate -- "No" --> Impl
    Gate -- "Yes" --> Done["6. Mark Status: Implemented"]
```

See [`../.agents/rules/spec-driven-development.md`](../.agents/rules/spec-driven-development.md) for the full rule set.

## Specifications Index

| Spec | Status | Module | Main Deliverable(s) |
| :--- | :--- | :--- | :--- |
| [`TEMPLATE.md`](TEMPLATE.md) | Template | — | Required structure for all new specs. |
| [`001-error-handling.md`](001-error-handling.md) | Implemented | `error` | `include/csqlite/error.h`, `src/error.c`, `tests/test_error.c` |
| [`002-connection.md`](002-connection.md) | Implemented | `connection` | `include/csqlite/connection.h`, `src/connection.c`, `tests/test_connection.c` |
| [`003-transactions.md`](003-transactions.md) | Implemented | `connection` | `include/csqlite/connection.h`, `src/connection.c`, `tests/test_transactions.c` |
| [`004-sql-buffer-and-identifiers.md`](004-sql-buffer-and-identifiers.md) | Implemented | `query` (internal) | `src/sql_buf.h`, `src/sql_buf.c`, `tests/test_sql_buf.c` |
| [`005-params-and-execution.md`](005-params-and-execution.md) | Implemented | `query` | `include/csqlite/value.h`, `src/value.c`, `src/stmt.h`, `src/stmt.c`, `tests/test_stmt.c` |
| [`006-query-select.md`](006-query-select.md) | Implemented | `query` | `include/csqlite/query.h`, `src/query_select.c`, `tests/test_query_select.c` |
| [`007-query-write.md`](007-query-write.md) | Implemented | `query` | `include/csqlite/query.h`, `src/query_write.c`, `src/query_internal.h`, `tests/test_query_write.c` |
| [`008-schema.md`](008-schema.md) | Implemented | `schema` | `include/csqlite/schema.h`, `src/schema.c`, `tests/test_schema.c` |
| [`009-schema-ddl.md`](009-schema-ddl.md) | Implemented | `schema` | `include/csqlite/schema.h`, `src/schema_ddl.c`, `tests/test_schema_ddl.c` |
| [`010-orm-crud.md`](010-orm-crud.md) | Implemented | `orm` | `include/csqlite/orm.h`, `include/csqlite/csqlite.h`, `src/orm.c`, `tests/test_orm.c` |
| [`011-usage-guide-and-verification.md`](011-usage-guide-and-verification.md) | Implemented | `docs` | `docs/USAGE.md`, `README.md` |
