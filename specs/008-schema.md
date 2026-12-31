# Spec 008: Declarative Models & Column Descriptors

- **Status**: Implemented
- **Module**: `schema`

## 1. Overview & Motivation
To let developers map plain C structs to SQLite tables without writing raw `CREATE TABLE` DDL or repetitive row-extraction boilerplate, `csqlite` needs a declarative metadata layer. This specification defines `csqlite_model`, `csqlite_column`, ergonomic `CSQLITE_MODEL(...)` macros using standard C11 `offsetof`, explicit nullable indicators, foreign-key references, and strict descriptor validation.

## 2. Scope & Non-Goals
### In Scope
- Public header `include/csqlite/schema.h` (zero `<sqlite3.h>` dependency).
- `csqlite_col_type` (`INT`, `REAL`, `TEXT`, `BLOB`), constraint bitmask flags (`PRIMARY KEY`, `AUTOINCREMENT`, `NOT NULL`, `UNIQUE`), and `CSQLITE_NO_OFFSET`.
- `csqlite_column` and `csqlite_model` descriptor structs.
- Declarative macros (`CSQLITE_MODEL`, `CSQLITE_PK`, `CSQLITE_INT`, `CSQLITE_REAL`, `CSQLITE_TEXT`, `CSQLITE_BLOB`, `CSQLITE_FK`, `CSQLITE_NULLABLE`).
- Validation (`csqlite_model_validate`) and lookup helpers (`csqlite_model_pk`, `csqlite_model_find_col`, `csqlite_col_type_sql`).

### Out of Scope (Non-Goals)
- SQL DDL execution (`csqlite_sync`, `csqlite_drop_table`) — covered in `specs/009-schema-ddl.md`.
- Mini-ORM CRUD (`csqlite_create`, `find_by_id`, `update`, `delete_by_id`) — covered in `specs/010-orm-crud.md`.
- Composite multi-column primary keys or heap-allocated `char *` struct fields (fixed `char[N]` buffers are mapped safely via `offsetof`/`sizeof`).

## 3. Public C11 API
```c
/* Header: include/csqlite/schema.h */
#ifndef CSQLITE_SCHEMA_H
#define CSQLITE_SCHEMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/error.h"

#define CSQLITE_NO_OFFSET ((size_t)-1)

typedef enum csqlite_col_type {
    CSQLITE_COL_INT = 0,
    CSQLITE_COL_REAL,
    CSQLITE_COL_TEXT,
    CSQLITE_COL_BLOB
} csqlite_col_type;

#define CSQLITE_COL_NONE          0U
#define CSQLITE_COL_PRIMARY_KEY   (1U << 0)
#define CSQLITE_COL_AUTOINCREMENT (1U << 1)
#define CSQLITE_COL_NOT_NULL      (1U << 2)
#define CSQLITE_COL_UNIQUE        (1U << 3)

#define CSQLITE_PRIMARY_KEY   CSQLITE_COL_PRIMARY_KEY
#define CSQLITE_AUTOINCREMENT CSQLITE_COL_AUTOINCREMENT
#define CSQLITE_NOT_NULL      CSQLITE_COL_NOT_NULL
#define CSQLITE_UNIQUE        CSQLITE_COL_UNIQUE

typedef struct csqlite_column {
    const char *name;
    csqlite_col_type type;
    size_t offset;
    size_t size;
    uint32_t flags;
    const char *fk_table;
    const char *fk_column;
    size_t null_offset;
} csqlite_column;

typedef struct csqlite_model {
    const char *table_name;
    size_t struct_size;
    const csqlite_column *columns;
    size_t column_count;
} csqlite_model;

/* Macros: CSQLITE_PK, CSQLITE_INT, CSQLITE_REAL, CSQLITE_TEXT,
 *         CSQLITE_BLOB, CSQLITE_FK, CSQLITE_NULLABLE, CSQLITE_MODEL */

csqlite_status csqlite_model_validate(const csqlite_model *model);
const csqlite_column *csqlite_model_pk(const csqlite_model *model);
const csqlite_column *csqlite_model_find_col(const csqlite_model *model,
                                             const char *name);
const char *csqlite_col_type_sql(csqlite_col_type type);

#endif /* CSQLITE_SCHEMA_H */
```

## 4. Behavior & Invariants
- **`csqlite_model_validate(model)`** enforces all invariants below and returns `CSQLITE_OK` or `CSQLITE_ERR_INVALID_ARG`:
  - `model != NULL`, `model->columns != NULL`, `model->column_count > 0`, `model->struct_size > 0`.
  - `csqlite_ident_is_valid(model->table_name)`.
  - Every column `col` satisfies:
    - `csqlite_ident_is_valid(col->name)`.
    - No duplicate column names (compared ASCII case-insensitively, matching SQLite column name semantics).
    - Valid `col->type` (`INT`, `REAL`, `TEXT`, `BLOB`).
    - Valid `col->size` for `col->type`:
      - `CSQLITE_COL_INT`: `sizeof(int32_t)` or `sizeof(int64_t)`
      - `CSQLITE_COL_REAL`: `sizeof(float)` or `sizeof(double)`
      - `CSQLITE_COL_TEXT`: `>= 2U` (at least 1 character plus NUL terminator)
      - `CSQLITE_COL_BLOB`: `>= 1U`
    - All field and nullable indicator byte ranges must be pairwise disjoint, including each field and its own indicator. Reject overlaps with `CSQLITE_ERR_INVALID_ARG`. Adjacent ranges are valid.
    - Overflow-safe struct bounds: `col->offset <= model->struct_size && col->size <= model->struct_size - col->offset`.
    - No unknown flag bits outside `PRIMARY_KEY | AUTOINCREMENT | NOT_NULL | UNIQUE`.
    - If `CSQLITE_COL_AUTOINCREMENT` is set, `CSQLITE_COL_PRIMARY_KEY` must also be set and `col->type == CSQLITE_COL_INT && col->size == sizeof(int64_t)`.
    - Foreign key fields: either `fk_table == NULL && fk_column == NULL`, or both are non-`NULL` valid SQL identifiers.
    - Nullable indicator: if `col->null_offset != CSQLITE_NO_OFFSET`, `col->null_offset <= model->struct_size && sizeof(bool) <= model->struct_size - col->null_offset`, and neither `PRIMARY_KEY` nor `NOT_NULL` may be set on that column.
  - Exactly `1` column has `CSQLITE_COL_PRIMARY_KEY` set (`pk_count == 1`).
- **`csqlite_model_pk(model)`**: returns the first column with `CSQLITE_COL_PRIMARY_KEY` set, or `NULL` if `model == NULL`, `model->columns == NULL`, or no PK exists.
- **`csqlite_model_find_col(model, name)`**: returns the column matching `name` (exact `strcmp`), or `NULL` if any argument is invalid/empty or not found.
- **`csqlite_col_type_sql(type)`**: returns `"INTEGER"`, `"REAL"`, `"TEXT"`, `"BLOB"`, or `NULL` for an unrecognized `csqlite_col_type`.

## 5. Memory & Resource Ownership
- `csqlite_model` and `csqlite_column` arrays are caller-owned (typically `static const` via `CSQLITE_MODEL(...)`).
- No heap allocations are performed by any Schema metadata/validation function.
- Returned pointers from `csqlite_model_pk()`, `csqlite_model_find_col()`, and `csqlite_col_type_sql()` are borrowed pointers (either into `model->columns` or static string literals) and must not be freed.

## 6. Error Handling
| Condition | Return Code / Value | Side Effects / Cleanup |
| :--- | :--- | :--- |
| Valid model descriptor | `CSQLITE_OK` | None |
| `NULL` model/columns, empty model/struct, invalid table/column name | `CSQLITE_ERR_INVALID_ARG` | None |
| Case-insensitive duplicate column name | `CSQLITE_ERR_INVALID_ARG` | None |
| Missing PK (`0`) or multiple PKs (`> 1`), or invalid `AUTOINCREMENT` type/size | `CSQLITE_ERR_INVALID_ARG` | None |
| Out-of-bounds/overflowing `offset`/`size`, invalid type/size, or unknown flag bits | `CSQLITE_ERR_INVALID_ARG` | None |
| Half-specified/invalid FK or invalid/conflicting `null_offset` | `CSQLITE_ERR_INVALID_ARG` | None |
| Lookup miss or `NULL` arg in `_pk` / `_find_col` / `_type_sql` | `NULL` | None |

## 7. Automated Regression Test Cases & Acceptance Criteria
- [x] Reject overlapping fields, shared indicators and indicators inside any field.
- [x] **Valid declarative models**: Define `User` and `Post` using `CSQLITE_MODEL`, `CSQLITE_PK`, `CSQLITE_TEXT`, `CSQLITE_INT`, `CSQLITE_REAL`, `CSQLITE_BLOB`, `CSQLITE_FK`, and `CSQLITE_NULLABLE`; validate both (`CSQLITE_OK`), verify `_pk()`, `_find_col()`, `_type_sql()`, and exact `offsetof`/`sizeof` metadata.
- [x] **Null, empty, and invalid identifiers**: Reject `NULL` model, `NULL` columns, `column_count == 0`, `struct_size == 0`, invalid/injection `table_name`, invalid/injection column `name`, and `NULL`/missing lookups.
- [x] **Duplicate columns (case-insensitive)**: Reject exact duplicate `"email"` and case-insensitive duplicate `"Email"` vs `"email"`.
- [x] **Primary key & AUTOINCREMENT rules**: Reject 0 PKs, 2 PKs, `AUTOINCREMENT` without `PRIMARY KEY`, and `AUTOINCREMENT` on `TEXT` or 32-bit `int`.
- [x] **Offsets, sizes, types, and flags**: Reject `offset + size > struct_size`, `SIZE_MAX` overflow offset, `TEXT` size 1, `BLOB` size 0, `INT` size 3, `REAL` size 1, unknown `type`, and unknown flag bits.
- [x] **Foreign key & nullable indicator rules**: Reject half-specified FK (`fk_table != NULL && fk_column == NULL` and vice versa), invalid FK identifier, out-of-bounds `null_offset`, and `null_offset` combined with `PRIMARY KEY` or `NOT NULL`.
- [x] **Regression check**: All existing (`error`, `connection`, `transactions`, `sql_buf`, `stmt`, `query_select`, `query_write`) and new (`schema`) tests pass under `make test` and `make ASAN=1 test` with zero warnings and zero leaks.
