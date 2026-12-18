#include "csqlite/value.h"

csqlite_value csqlite_null(void)
{
    csqlite_value val = {0};
    val.type = CSQLITE_VAL_NULL;
    return val;
}

csqlite_value csqlite_int(int64_t v)
{
    csqlite_value val = {0};
    val.type = CSQLITE_VAL_INT;
    val.as.i64 = v;
    return val;
}

csqlite_value csqlite_real(double v)
{
    csqlite_value val = {0};
    val.type = CSQLITE_VAL_REAL;
    val.as.f64 = v;
    return val;
}

csqlite_value csqlite_text(const char *s)
{
    csqlite_value val = {0};

    if (s == NULL) {
        return csqlite_null();
    }

    val.type = CSQLITE_VAL_TEXT;
    val.as.text = s;
    return val;
}

csqlite_value csqlite_blob(const void *data, size_t size)
{
    csqlite_value val = {0};

    if (data == NULL && size == 0) {
        return csqlite_null();
    }

    val.type = CSQLITE_VAL_BLOB;
    val.as.blob.data = data;
    val.as.blob.size = size;
    return val;
}
