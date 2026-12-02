#include "csqlite/error.h"

const char *csqlite_status_str(csqlite_status status)
{
    switch (status) {
    case CSQLITE_OK:
        return "ok";
    case CSQLITE_ERR_INVALID_ARG:
        return "invalid argument";
    case CSQLITE_ERR_NOMEM:
        return "out of memory";
    case CSQLITE_ERR_OPEN:
        return "failed to open database";
    case CSQLITE_ERR_SQL:
        return "sql error";
    case CSQLITE_ERR_CONSTRAINT:
        return "constraint violation";
    case CSQLITE_ERR_NOT_FOUND:
        return "not found";
    case CSQLITE_ERR_STATE:
        return "invalid state";
    case CSQLITE_ERR_RANGE:
        return "value out of range";
    case CSQLITE_ERR_IO:
        return "i/o error";
    case CSQLITE_ERR_INTERNAL:
        return "internal error";
    default:
        return "unknown error";
    }
}
