#ifndef CSQLITE_ERROR_H
#define CSQLITE_ERROR_H

typedef enum csqlite_status {
    CSQLITE_OK = 0,
    CSQLITE_ERR_INVALID_ARG,
    CSQLITE_ERR_NOMEM,
    CSQLITE_ERR_OPEN,
    CSQLITE_ERR_SQL,
    CSQLITE_ERR_CONSTRAINT,
    CSQLITE_ERR_NOT_FOUND,
    CSQLITE_ERR_STATE,
    CSQLITE_ERR_RANGE,
    CSQLITE_ERR_IO,
    CSQLITE_ERR_INTERNAL
} csqlite_status;

const char *csqlite_status_str(csqlite_status status);

#endif /* CSQLITE_ERROR_H */
