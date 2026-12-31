#include <math.h>
#include <string.h>

#include "stmt.h"
#include "test_harness.h"

typedef struct five_types_row {
    int seen;
    int col0_type;
    int64_t col1_i64;
    double col2_f64;
    char col3_text[64];
    unsigned char col4_blob[16];
    int col4_len;
    int col5_type;
    int col5_len;
} five_types_row;

typedef struct count_rows_ctx {
    int rows_visited;
    char last_name[128];
    int abort_after;
} count_rows_ctx;

static csqlite_status on_five_types_row(sqlite3_stmt *stmt, void *ctx)
{
    five_types_row *row = (five_types_row *)ctx;
    const unsigned char *txt = NULL;
    const void *blob = NULL;

    row->seen++;
    row->col0_type = sqlite3_column_type(stmt, 0);
    row->col1_i64 = (int64_t)sqlite3_column_int64(stmt, 1);
    row->col2_f64 = sqlite3_column_double(stmt, 2);

    txt = sqlite3_column_text(stmt, 3);
    if (txt != NULL) {
        (void)snprintf(row->col3_text, sizeof(row->col3_text), "%s",
                       (const char *)txt);
    }

    row->col4_len = sqlite3_column_bytes(stmt, 4);
    blob = sqlite3_column_blob(stmt, 4);
    if (blob != NULL && row->col4_len > 0 &&
        (size_t)row->col4_len <= sizeof(row->col4_blob)) {
        memcpy(row->col4_blob, blob, (size_t)row->col4_len);
    }

    row->col5_type = sqlite3_column_type(stmt, 5);
    row->col5_len = sqlite3_column_bytes(stmt, 5);
    return CSQLITE_OK;
}

static csqlite_status on_count_row(sqlite3_stmt *stmt, void *ctx)
{
    count_rows_ctx *info = (count_rows_ctx *)ctx;
    const unsigned char *txt = sqlite3_column_text(stmt, 0);

    info->rows_visited++;
    if (txt != NULL) {
        (void)snprintf(info->last_name, sizeof(info->last_name), "%s",
                       (const char *)txt);
    }

    if (info->abort_after > 0 && info->rows_visited >= info->abort_after) {
        return CSQLITE_ERR_RANGE;
    }

    return CSQLITE_OK;
}

static void test_value_constructors_and_param_list(csqlite_test_state *state)
{
    csqlite_param_list list;
    csqlite_value v = {0};
    csqlite_value invalid_val = {0};
    char stack_str[32] = "hello";
    unsigned char stack_blob[4] = {0x01, 0x00, 0xFE, 0x7F};
    int i = 0;

    csqlite_param_list_init(NULL);
    csqlite_param_list_destroy(NULL);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_param_list_count(NULL));
    TEST_ASSERT(state, csqlite_param_list_get(NULL, 0) == NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_VAL_NULL, csqlite_null().type);
    TEST_ASSERT_EQ_INT(state, CSQLITE_VAL_NULL, csqlite_text(NULL).type);
    TEST_ASSERT_EQ_INT(state, CSQLITE_VAL_NULL, csqlite_blob(NULL, 0).type);

    v = csqlite_int(-42);
    TEST_ASSERT_EQ_INT(state, CSQLITE_VAL_INT, v.type);
    TEST_ASSERT_EQ_INT(state, -42, v.as.i64);

    v = csqlite_real(3.25);
    TEST_ASSERT_EQ_INT(state, CSQLITE_VAL_REAL, v.type);
    TEST_ASSERT(state, v.as.f64 == 3.25);

    csqlite_param_list_init(&list);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_param_list_count(&list));

    /* Reject invalid parameter list inputs cleanly. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_param_list_push(NULL, csqlite_null()));

    invalid_val.type = (csqlite_value_type)99;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_param_list_push(&list, invalid_val));

    invalid_val.type = CSQLITE_VAL_TEXT;
    invalid_val.as.text = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_param_list_push(&list, invalid_val));

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_param_list_push(&list, csqlite_blob(NULL, 5)));

    /* Deep copy check: mutating stack buffers after push must not affect list. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&list, csqlite_text(stack_str)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&list,
                                               csqlite_blob(stack_blob, sizeof(stack_blob))));
    memcpy(stack_str, "XXXXX", 6);
    memset(stack_blob, 0xAA, sizeof(stack_blob));

    TEST_ASSERT_EQ_STR(state, "hello",
                       csqlite_param_list_get(&list, 0)->as.text);
    TEST_ASSERT(state,
                memcmp(csqlite_param_list_get(&list, 1)->as.blob.data,
                       "\x01\x00\xFE\x7F", 4) == 0);

    /* Trigger geometric growth beyond initial capacity (8 -> 16 -> 32). */
    for (i = 0; i < 20; i++) {
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                           csqlite_param_list_push(&list, csqlite_int(i)));
    }
    TEST_ASSERT_EQ_INT(state, 22, csqlite_param_list_count(&list));
    TEST_ASSERT_EQ_INT(state, 19, csqlite_param_list_get(&list, 21)->as.i64);
    TEST_ASSERT(state, csqlite_param_list_get(&list, 22) == NULL);

    /* Idempotent double destroy. */
    csqlite_param_list_destroy(&list);
    csqlite_param_list_destroy(&list);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_param_list_count(&list));
}

static void test_stmt_bind_all_five_types(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_param_list params;
    five_types_row row = {0};
    const unsigned char raw_blob[5] = {0x10, 0x00, 0x20, 0xFF, 0x42};
    const char empty_marker = '\0';
    double diff = 0.0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE payload ("
                                    "c_null TEXT, "
                                    "c_int INTEGER, "
                                    "c_real REAL, "
                                    "c_text TEXT, "
                                    "c_blob BLOB, "
                                    "c_empty_blob BLOB"
                                    ");"));

    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_null()));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params,
                                               csqlite_int(9000000000000LL)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_real(3.25)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_text("csqlite")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params,
                                               csqlite_blob(raw_blob, sizeof(raw_blob))));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params,
                                               csqlite_blob(&empty_marker, 0)));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_exec(conn,
                                         "INSERT INTO payload VALUES (?, ?, ?, ?, ?, ?);",
                                         &params));
    csqlite_param_list_destroy(&params);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_query(conn,
                                          "SELECT c_null, c_int, c_real, "
                                          "c_text, c_blob, c_empty_blob FROM payload;",
                                          NULL, on_five_types_row, &row));

    TEST_ASSERT_EQ_INT(state, 1, row.seen);
    TEST_ASSERT_EQ_INT(state, SQLITE_NULL, row.col0_type);
    TEST_ASSERT_EQ_INT(state, 9000000000000LL, row.col1_i64);
    diff = row.col2_f64 - 3.25;
    if (diff < 0.0) {
        diff = -diff;
    }
    TEST_ASSERT(state, diff < 1e-9);
    TEST_ASSERT_EQ_STR(state, "csqlite", row.col3_text);
    TEST_ASSERT_EQ_INT(state, 5, row.col4_len);
    TEST_ASSERT(state, memcmp(row.col4_blob, raw_blob, sizeof(raw_blob)) == 0);
    TEST_ASSERT_EQ_INT(state, SQLITE_BLOB, row.col5_type);
    TEST_ASSERT_EQ_INT(state, 0, row.col5_len);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_stmt_sql_injection_is_literal_data(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_param_list params;
    count_rows_ctx ctx = {0};
    const char *evil = "' OR '1'='1'; DROP TABLE items; --";

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT);"));

    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_text(evil)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_exec(conn,
                                         "INSERT INTO items (name) VALUES (?);",
                                         &params));

    /* Querying with the injection payload finds only the exact literal row. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_query(conn,
                                          "SELECT name FROM items WHERE name = ?;",
                                          &params, on_count_row, &ctx));
    TEST_ASSERT_EQ_INT(state, 1, ctx.rows_visited);
    TEST_ASSERT_EQ_STR(state, evil, ctx.last_name);
    csqlite_param_list_destroy(&params);

    /* A non-matching query confirms there is no boolean bypass. */
    memset(&ctx, 0, sizeof(ctx));
    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_text("normal")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_query(conn,
                                          "SELECT name FROM items WHERE name = ?;",
                                          &params, on_count_row, &ctx));
    TEST_ASSERT_EQ_INT(state, 0, ctx.rows_visited);
    csqlite_param_list_destroy(&params);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_stmt_rejects_invalid_args_and_multi_stmt(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_param_list params;
    count_rows_ctx ctx = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(NULL, "SELECT 1;", NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_query(NULL, "SELECT 1;", NULL, on_count_row, &ctx));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn, "CREATE TABLE items (id INTEGER PRIMARY KEY);"));

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn, NULL, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn, "", NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn, "   \t\n  ", NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_query(conn, "SELECT 1;", NULL, NULL, NULL));

    /* Stacked multi-statement SQL must be rejected without running DROP TABLE. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn,
                                         "SELECT 1; DROP TABLE items;",
                                         NULL));

    /* Single trailing semicolon with whitespace must still succeed. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_exec(conn, "INSERT INTO items (id) VALUES (1);  ", NULL));

    /* Too few parameters (1 expected, 0 provided). */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn,
                                         "INSERT INTO items (id) VALUES (?);",
                                         NULL));

    /* Too many parameters (0 expected, 1 provided). */
    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_int(2)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_stmt_exec(conn, "SELECT 1;", &params));
    csqlite_param_list_destroy(&params);

    /* Confirm items table still exists and no statement handles were leaked. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_query(conn, "SELECT id FROM items;",
                                          NULL, on_count_row, &ctx));
    TEST_ASSERT_EQ_INT(state, 1, ctx.rows_visited);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_stmt_constraint_error_and_cleanup(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_param_list params;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE users (id INTEGER PRIMARY KEY, email TEXT UNIQUE);"));

    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_param_list_push(&params, csqlite_text("a@b.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_stmt_exec(conn,
                                         "INSERT INTO users (email) VALUES (?);",
                                         &params));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT,
                       csqlite_stmt_exec(conn,
                                         "INSERT INTO users (email) VALUES (?);",
                                         &params));
    csqlite_param_list_destroy(&params);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_stmt_query_callback_early_abort(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    count_rows_ctx ctx = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE nums (name TEXT);"
                                    "INSERT INTO nums VALUES ('one'), ('two'), ('three');"));

    ctx.abort_after = 2;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_stmt_query(conn, "SELECT name FROM nums;",
                                          NULL, on_count_row, &ctx));
    TEST_ASSERT_EQ_INT(state, 2, ctx.rows_visited);
    TEST_ASSERT_EQ_STR(state, "two", ctx.last_name);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}


static void test_reject_nan_parameter(csqlite_test_state *state)
{
    csqlite_param_list params;
    csqlite_param_list_init(&params);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_param_list_push(&params, csqlite_real(NAN)));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_param_list_count(&params));
    csqlite_param_list_destroy(&params);
}

void register_stmt_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "stmt");
    TEST_RUN(state, test_reject_nan_parameter);
    TEST_RUN(state, test_value_constructors_and_param_list);
    TEST_RUN(state, test_stmt_bind_all_five_types);
    TEST_RUN(state, test_stmt_sql_injection_is_literal_data);
    TEST_RUN(state, test_stmt_rejects_invalid_args_and_multi_stmt);
    TEST_RUN(state, test_stmt_constraint_error_and_cleanup);
    TEST_RUN(state, test_stmt_query_callback_early_abort);
}
