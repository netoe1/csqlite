#ifndef CSQLITE_ERROR_H
#define CSQLITE_ERROR_H

/*
 * Unified status codes returned by all public csqlite APIs.
 * CSQLITE_OK is guaranteed to be 0; all failure codes are positive integers.
 */
typedef enum csqlite_status {
    CSQLITE_OK = 0,          /* Operation succeeded */
    CSQLITE_ERR_INVALID_ARG, /* NULL or invalid argument passed by caller */
    CSQLITE_ERR_NOMEM,       /* Heap allocation failed */
    CSQLITE_ERR_OPEN,        /* Failed to open or initialize SQLite database */
    CSQLITE_ERR_SQL,         /* General SQL syntax or execution error */
    CSQLITE_ERR_CONSTRAINT,  /* UNIQUE, NOT NULL, FOREIGN KEY, or CHECK violation */
    CSQLITE_ERR_NOT_FOUND,   /* Requested row absent or no row inserted */
    CSQLITE_ERR_STATE,       /* Operation invalid in current connection/object state */
    CSQLITE_ERR_RANGE,       /* Numeric/index value out of valid range */
    CSQLITE_ERR_IO,          /* Underlying filesystem or SQLite I/O error */
    CSQLITE_ERR_INTERNAL     /* Unexpected internal library failure */
} csqlite_status;

/*
 * Returns a human-readable, static English description for a status code.
 * Never returns NULL; unrecognized values return "unknown error".
 * The returned pointer has static storage duration and must not be freed.
 */
const char *csqlite_status_str(csqlite_status status);

#endif /* CSQLITE_ERROR_H */
