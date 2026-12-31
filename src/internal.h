#ifndef CSQLITE_INTERNAL_H
#define CSQLITE_INTERNAL_H

#include <sqlite3.h>

#include "csqlite/connection.h"
#include "csqlite/error.h"

/*
 * Internal definition of the opaque csqlite_conn handle.
 * Kept private so public headers do not expose <sqlite3.h>.
 */
struct csqlite_conn {
    sqlite3 *db;
    bool in_tx_callback;
};

/*
 * Maps a raw SQLite return code (including extended error codes)
 * to the corresponding public csqlite_status value.
 */
csqlite_status csqlite_map_sqlite_err(int sqlite_rc);

#endif /* CSQLITE_INTERNAL_H */
