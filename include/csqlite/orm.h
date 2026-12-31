#ifndef CSQLITE_ORM_H
#define CSQLITE_ORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"
#include "csqlite/query.h"
#include "csqlite/schema.h"

/*
 * Supply storage matching the model's struct_size for each entity.
 * Invalid models leave find-by-ID entity storage untouched. Row mapping
 * returns CSQLITE_ERR_RANGE for embedded NUL in TEXT or float overflow.
 * CSQLITE_ERR_RANGE also applies if a primary key would be rounded to float
 * or padded with zero bytes in a fixed BLOB field. Row mapping returns
 * CSQLITE_ERR_SQL for incompatible SQLite storage classes. NaN writes return
 * CSQLITE_ERR_RANGE.
 */

/*
 * Inserts `entity` into the table described by `model` using the implicit
 * default connection. For AUTOINCREMENT primary keys, writes the generated
 * rowid back into `entity`'s PK field on CSQLITE_OK. Returns
 * CSQLITE_ERR_NOT_FOUND if no row was inserted, leaving the entity unchanged.
 * Returns CSQLITE_ERR_STATE if no default connection is active.
 */
csqlite_status csqlite_create(const csqlite_model *model, void *entity);

/*
 * Inserts `entity` into the table described by `model` using explicit
 * connection `conn`. For AUTOINCREMENT primary keys, writes the generated
 * rowid back into `entity`'s PK field on CSQLITE_OK. Returns
 * CSQLITE_ERR_NOT_FOUND if no row was inserted, leaving the entity unchanged.
 */
csqlite_status csqlite_create_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 void *entity);

/*
 * Looks up a single row by integer primary key `id` on the implicit default
 * connection. On hit, populates caller-owned `out_entity` and sets
 * `*out_found = true`. On miss, zeroes `out_entity`, sets `*out_found = false`,
 * and returns CSQLITE_OK.
 */
csqlite_status csqlite_find_by_id(const csqlite_model *model,
                                  int64_t id,
                                  void *out_entity,
                                  bool *out_found);

/*
 * Looks up a single row by integer primary key `id` on explicit connection
 * `conn`. On hit, populates `out_entity` and sets `*out_found = true`.
 * On miss, zeroes `out_entity`, sets `*out_found = false`, and returns CSQLITE_OK.
 */
csqlite_status csqlite_find_by_id_on(csqlite_conn *conn,
                                     const csqlite_model *model,
                                     int64_t id,
                                     void *out_entity,
                                     bool *out_found);

/*
 * Fetches up to `max_items` rows for `model` ordered by primary key ascending
 * into caller-owned `out_array` using the implicit default connection.
 * Writes the number of populated structs to `*out_count`.
 */
csqlite_status csqlite_find_all(const csqlite_model *model,
                                void *out_array,
                                size_t max_items,
                                size_t *out_count);

/*
 * Fetches up to `max_items` rows for `model` ordered by primary key ascending
 * into caller-owned `out_array` using explicit connection `conn`.
 * Writes the number of populated structs to `*out_count`.
 */
csqlite_status csqlite_find_all_on(csqlite_conn *conn,
                                   const csqlite_model *model,
                                   void *out_array,
                                   size_t max_items,
                                   size_t *out_count);

/*
 * Updates all non-PK columns of the row matching `entity`'s primary key on
 * the implicit default connection. Returns CSQLITE_ERR_NOT_FOUND if no row
 * matched the primary key.
 */
csqlite_status csqlite_update(const csqlite_model *model, const void *entity);

/*
 * Updates all non-PK columns of the row matching `entity`'s primary key on
 * explicit connection `conn`. Returns CSQLITE_ERR_NOT_FOUND if no row
 * matched the primary key.
 */
csqlite_status csqlite_update_on(csqlite_conn *conn,
                                 const csqlite_model *model,
                                 const void *entity);

/*
 * Deletes the row matching integer primary key `id` on the implicit default
 * connection. Returns CSQLITE_ERR_NOT_FOUND if no row matched `id`.
 */
csqlite_status csqlite_delete_by_id(const csqlite_model *model, int64_t id);

/*
 * Deletes the row matching integer primary key `id` on explicit connection
 * `conn`. Returns CSQLITE_ERR_NOT_FOUND if no row matched `id`.
 */
csqlite_status csqlite_delete_by_id_on(csqlite_conn *conn,
                                       const csqlite_model *model,
                                       int64_t id);

/*
 * Allocates a model-bound SELECT query targeting `model`, projecting every
 * model column table-qualified ("table"."col") in descriptor order so joins
 * remain unambiguous. Caller owns the returned handle (csqlite_query_free()).
 * `model` must outlive the returned query. Returns NULL on invalid model or OOM.
 */
csqlite_query *csqlite_from(const csqlite_model *model);

/*
 * Appends an INNER JOIN against `target_model`'s table to `q`.
 * Validates `target_model` and latches CSQLITE_ERR_INVALID_ARG on `q` if invalid.
 */
csqlite_status csqlite_join(csqlite_query *q,
                            const csqlite_model *target_model,
                            const char *left_col,
                            const char *right_col);

/*
 * Appends a LEFT JOIN against `target_model`'s table to `q`.
 * Validates `target_model` and latches CSQLITE_ERR_INVALID_ARG on `q` if invalid.
 */
csqlite_status csqlite_left_join(csqlite_query *q,
                                 const csqlite_model *target_model,
                                 const char *left_col,
                                 const char *right_col);

/*
 * Executes model-bound SELECT query `q` on the implicit default connection,
 * mapping up to `max_items` rows into caller-owned `out_array` and writing the
 * populated count to `*out_count`. Rejects non-csqlite_from() queries with
 * CSQLITE_ERR_STATE.
 */
csqlite_status csqlite_fetch_all(csqlite_query *q,
                                 void *out_array,
                                 size_t max_items,
                                 size_t *out_count);

/*
 * Executes model-bound SELECT query `q` on explicit connection `conn`,
 * mapping up to `max_items` rows into caller-owned `out_array` and writing the
 * populated count to `*out_count`. Rejects non-csqlite_from() queries with
 * CSQLITE_ERR_STATE.
 */
csqlite_status csqlite_fetch_all_on(csqlite_conn *conn,
                                    csqlite_query *q,
                                    void *out_array,
                                    size_t max_items,
                                    size_t *out_count);

#endif /* CSQLITE_ORM_H */
