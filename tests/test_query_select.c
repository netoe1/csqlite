#include <string.h>

#include "csqlite/query.h"
#include "test_harness.h"

typedef struct collected_users {
    int count;
    int64_t ids[8];
    char names[8][64];
    int64_t ages[8];
    int abort_after;
} collected_users;

typedef struct joined_post {
    int count;
    char titles[8][64];
    char authors[8][64];
    bool author_is_null[8];
} joined_post;

typedef struct five_types_check {
    int seen;
    int col_count;
    char col0_name[32];
    bool col0_is_null;
    int64_t col1_int;
    double col2_real;
    char col3_text[64];
    unsigned char col4_blob[16];
    size_t col4_size;
    bool col5_is_null;
    const void *col5_blob_ptr;
    size_t col5_size;
    bool oob_is_null;
    int64_t oob_int;
    const char *oob_text;
    const void *oob_blob;
    size_t oob_blob_size;
} five_types_check;

static csqlite_status on_collect_user(const csqlite_row *row, void *ctx)
{
    collected_users *out = (collected_users *)ctx;
    const char *name = NULL;

    if (out->count < 8) {
        out->ids[out->count] = csqlite_row_int(row, 0);
        name = csqlite_row_text(row, 1);
        (void)snprintf(out->names[out->count], sizeof(out->names[out->count]),
                       "%s", name != NULL ? name : "");
        out->ages[out->count] = csqlite_row_int(row, 2);
    }
    out->count++;

    if (out->abort_after > 0 && out->count >= out->abort_after) {
        return CSQLITE_ERR_RANGE;
    }

    return CSQLITE_OK;
}

static csqlite_status on_joined_post(const csqlite_row *row, void *ctx)
{
    joined_post *out = (joined_post *)ctx;
    const char *title = csqlite_row_text(row, 0);
    const char *author = csqlite_row_text(row, 1);

    if (out->count < 8) {
        (void)snprintf(out->titles[out->count], sizeof(out->titles[out->count]),
                       "%s", title != NULL ? title : "");
        out->author_is_null[out->count] = csqlite_row_is_null(row, 1);
        (void)snprintf(out->authors[out->count],
                       sizeof(out->authors[out->count]),
                       "%s", author != NULL ? author : "");
    }
    out->count++;
    return CSQLITE_OK;
}

static csqlite_status on_five_types_query(const csqlite_row *row, void *ctx)
{
    five_types_check *res = (five_types_check *)ctx;
    const char *cname = NULL;
    const char *txt = NULL;
    const void *blob = NULL;

    res->seen++;
    res->col_count = csqlite_row_col_count(row);

    cname = csqlite_row_col_name(row, 0);
    (void)snprintf(res->col0_name, sizeof(res->col0_name), "%s",
                   cname != NULL ? cname : "");
    res->col0_is_null = csqlite_row_is_null(row, 0);
    res->col1_int = csqlite_row_int(row, 1);
    res->col2_real = csqlite_row_real(row, 2);

    txt = csqlite_row_text(row, 3);
    (void)snprintf(res->col3_text, sizeof(res->col3_text), "%s",
                   txt != NULL ? txt : "");

    blob = csqlite_row_blob(row, 4, &res->col4_size);
    if (blob != NULL && res->col4_size > 0 &&
        res->col4_size <= sizeof(res->col4_blob)) {
        memcpy(res->col4_blob, blob, res->col4_size);
    }

    res->col5_is_null = csqlite_row_is_null(row, 5);
    res->col5_blob_ptr = csqlite_row_blob(row, 5, &res->col5_size);

    /* Exercise out-of-bounds and NULL row safety. */
    res->oob_is_null = csqlite_row_is_null(row, 99);
    res->oob_int = csqlite_row_int(NULL, 0);
    res->oob_text = csqlite_row_text(row, -1);
    res->oob_blob_size = 123U;
    res->oob_blob = csqlite_row_blob(row, 99, &res->oob_blob_size);

    return CSQLITE_OK;
}

static void test_select_sql_generation_and_clauses(csqlite_test_state *state)
{
    csqlite_query *q = NULL;
    const char *sql1 = NULL;
    const char *sql2 = NULL;

    /* Default SELECT * */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_STR(state, "SELECT * FROM \"users\"", csqlite_query_sql(q));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_query_param_count(q));
    csqlite_query_free(q);

    /* Full clause combination */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "users.name"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_join(q, CSQLITE_JOIN_INNER, "roles",
                                          "users.role_id", "roles.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_join(q, CSQLITE_JOIN_LEFT, "profiles",
                                          "users.id", "profiles.user_id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_gte(q, "users.age", csqlite_int(18)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_and_where_like(q, "users.email",
                                              csqlite_text("%@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_or_where(q, "roles.name", CSQLITE_OP_EQ,
                                              csqlite_text("admin")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_is_not_null(q, "users.email"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_is_null(q, "profiles.bio"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "users.name", CSQLITE_ASC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "users.id", CSQLITE_DESC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_limit(q, 20));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_offset(q, 5));

    sql1 = csqlite_query_sql(q);
    TEST_ASSERT_EQ_STR(
        state,
        "SELECT \"users\".\"id\", \"users\".\"name\" FROM \"users\" "
        "INNER JOIN \"roles\" ON \"users\".\"role_id\" = \"roles\".\"id\" "
        "LEFT JOIN \"profiles\" ON \"users\".\"id\" = \"profiles\".\"user_id\" "
        "WHERE \"users\".\"age\" >= ? AND \"users\".\"email\" LIKE ? "
        "OR \"roles\".\"name\" = ? AND \"users\".\"email\" IS NOT NULL "
        "AND \"profiles\".\"bio\" IS NULL "
        "ORDER BY \"users\".\"name\" ASC, \"users\".\"id\" DESC "
        "LIMIT 20 OFFSET 5",
        sql1);
    TEST_ASSERT_EQ_INT(state, 3, csqlite_query_param_count(q));

    /* Calling csqlite_query_sql(q) repeatedly must be idempotent. */
    sql2 = csqlite_query_sql(q);
    TEST_ASSERT_EQ_STR(state, sql1, sql2);
    csqlite_query_free(q);

    /* OFFSET without LIMIT must emit LIMIT -1 OFFSET N for SQLite. */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_offset(q, 10));
    TEST_ASSERT_EQ_STR(state, "SELECT * FROM \"users\" LIMIT -1 OFFSET 10",
                       csqlite_query_sql(q));
    csqlite_query_free(q);
}

static void test_select_exec_filter_sort_paginate(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    collected_users res = {0};
    int64_t total = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE users ("
                                    "id INTEGER PRIMARY KEY, "
                                    "name TEXT NOT NULL, "
                                    "email TEXT NOT NULL, "
                                    "age INTEGER NOT NULL);"
                                    "INSERT INTO users VALUES "
                                    "(1, 'Zoe', 'zoe@example.com', 30),"
                                    "(2, 'Bob', 'bob@example.com', 17),"
                                    "(3, 'Alice', 'alice@example.com', 25),"
                                    "(4, 'Dan', 'dan@other.org', 40),"
                                    "(5, 'Carl', 'carl@example.com', 22);"));

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "name"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "age"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_gte(q, "age", csqlite_int(18)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_and_where_like(q, "email",
                                              csqlite_text("%@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "name", CSQLITE_ASC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_limit(q, 2));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_offset(q, 1));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, q, on_collect_user, &res));
    /* Sorted adults @example.com: Alice(25), Carl(22), Zoe(30) -> offset 1, limit 2 => Carl, Zoe */
    TEST_ASSERT_EQ_INT(state, 2, res.count);
    TEST_ASSERT_EQ_STR(state, "Carl", res.names[0]);
    TEST_ASSERT_EQ_INT(state, 22, res.ages[0]);
    TEST_ASSERT_EQ_STR(state, "Zoe", res.names[1]);
    TEST_ASSERT_EQ_INT(state, 30, res.ages[1]);

    /* Count ignores LIMIT/OFFSET and returns all 3 matching adults. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &total));
    TEST_ASSERT_EQ_INT(state, 3, total);

    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_select_join_and_null_predicates(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    joined_post res = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT);"
                                    "CREATE TABLE posts (id INTEGER PRIMARY KEY, user_id INTEGER, title TEXT);"
                                    "INSERT INTO users VALUES (1, 'Alice');"
                                    "INSERT INTO posts VALUES "
                                    "(10, 1, 'With Author'),"
                                    "(11, NULL, 'Draft');"));

    /* INNER JOIN + IS NOT NULL returns only posts with matching author. */
    q = csqlite_query_select("posts");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "posts.title"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "users.name"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_join(q, CSQLITE_JOIN_INNER, "users",
                                          "posts.user_id", "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_is_not_null(q, "posts.user_id"));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, q, on_joined_post, &res));
    TEST_ASSERT_EQ_INT(state, 1, res.count);
    TEST_ASSERT_EQ_STR(state, "With Author", res.titles[0]);
    TEST_ASSERT_EQ_STR(state, "Alice", res.authors[0]);
    TEST_ASSERT(state, !res.author_is_null[0]);
    csqlite_query_free(q);

    /* LEFT JOIN + IS NULL returns only orphan draft post. */
    memset(&res, 0, sizeof(res));
    q = csqlite_query_select("posts");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "posts.title"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "users.name"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_join(q, CSQLITE_JOIN_LEFT, "users",
                                          "posts.user_id", "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_is_null(q, "posts.user_id"));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, q, on_joined_post, &res));
    TEST_ASSERT_EQ_INT(state, 1, res.count);
    TEST_ASSERT_EQ_STR(state, "Draft", res.titles[0]);
    TEST_ASSERT(state, res.author_is_null[0]);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_select_default_connection_and_row_accessors(csqlite_test_state *state)
{
    csqlite_query *q = NULL;
    five_types_check res = {0};
    int64_t total = 0;
    double diff = 0.0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(csqlite_default_conn(),
                                    "CREATE TABLE t ("
                                    "c_null TEXT, c_int INTEGER, c_real REAL, "
                                    "c_text TEXT, c_blob BLOB, c_empty_blob BLOB);"
                                    "INSERT INTO t VALUES "
                                    "(NULL, 9000000000000, 2.5, 'ok', X'0100FE', X'');"));

    q = csqlite_query_select("t");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_neq(q, "c_int", csqlite_int(0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_lt(q, "c_real", csqlite_real(3.0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_lte(q, "c_real", csqlite_real(2.5)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_gt(q, "c_int", csqlite_int(10)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_like(q, "c_text", csqlite_text("o%")));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count(q, &total));
    TEST_ASSERT_EQ_INT(state, 1, total);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each(q, on_five_types_query, &res));
    TEST_ASSERT_EQ_INT(state, 1, res.seen);
    TEST_ASSERT_EQ_INT(state, 6, res.col_count);
    TEST_ASSERT_EQ_STR(state, "c_null", res.col0_name);
    TEST_ASSERT(state, res.col0_is_null);
    TEST_ASSERT_EQ_INT(state, 9000000000000LL, res.col1_int);
    diff = res.col2_real - 2.5;
    if (diff < 0.0) {
        diff = -diff;
    }
    TEST_ASSERT(state, diff < 1e-9);
    TEST_ASSERT_EQ_STR(state, "ok", res.col3_text);
    TEST_ASSERT_EQ_INT(state, 3, res.col4_size);
    TEST_ASSERT(state, memcmp(res.col4_blob, "\x01\x00\xFE", 3) == 0);
    TEST_ASSERT(state, !res.col5_is_null);
    TEST_ASSERT(state, res.col5_blob_ptr != NULL);
    TEST_ASSERT_EQ_INT(state, 0, res.col5_size);

    /* Out-of-bounds & NULL row safety */
    TEST_ASSERT(state, res.oob_is_null);
    TEST_ASSERT_EQ_INT(state, 0, res.oob_int);
    TEST_ASSERT(state, res.oob_text == NULL);
    TEST_ASSERT(state, res.oob_blob == NULL);
    TEST_ASSERT_EQ_INT(state, 0, res.oob_blob_size);

    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_select_empty_result_and_early_abort(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    collected_users res = {0};
    int64_t total = -1;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER);"
                                    "INSERT INTO users VALUES (1, 'A', 10), (2, 'B', 20), (3, 'C', 30);"));

    /* Empty result set */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_eq(q, "id", csqlite_int(999)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &total));
    TEST_ASSERT_EQ_INT(state, 0, total);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, q, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, 0, res.count);
    csqlite_query_free(q);

    /* Early abort propagated cleanly */
    memset(&res, 0, sizeof(res));
    res.abort_after = 2;
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_order_by(q, "id", CSQLITE_ASC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_query_each_on(conn, q, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, 2, res.count);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_select_sql_injection_blocked(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    collected_users res = {0};
    const char *evil = "' OR '1'='1'; DROP TABLE users; --";

    TEST_ASSERT(state, csqlite_query_select(NULL) == NULL);
    TEST_ASSERT(state, csqlite_query_select("") == NULL);
    TEST_ASSERT(state, csqlite_query_select("users; DROP TABLE users") == NULL);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_column(q, "id; DROP TABLE users"));
    TEST_ASSERT(state, csqlite_query_sql(q) == NULL);
    csqlite_query_free(q);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_join(q, CSQLITE_JOIN_INNER, "roles--",
                                          "users.id", "roles.id"));
    csqlite_query_free(q);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_order_by(q, "id DESC; --", CSQLITE_ASC));
    csqlite_query_free(q);

    /* Injection payload in WHERE value is safely parameterized as literal data. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER);"
                                    "INSERT INTO users VALUES (1, 'Alice', 20);"));

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_eq(q, "name", csqlite_text(evil)));
    TEST_ASSERT_EQ_STR(state, "SELECT * FROM \"users\" WHERE \"name\" = ?",
                       csqlite_query_sql(q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, q, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, 0, res.count);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_select_error_paths_and_sticky_status(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    collected_users res = {0};
    int64_t total = 99;

    csqlite_query_free(NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_status(NULL));
    TEST_ASSERT(state, csqlite_query_sql(NULL) == NULL);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_query_param_count(NULL));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_row_col_count(NULL));
    TEST_ASSERT(state, csqlite_row_col_name(NULL, 0) == NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_column(NULL, "id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_each(NULL, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_count(NULL, &total));
    TEST_ASSERT_EQ_INT(state, 0, total);

    /* Disconnected default connection errors */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_each(q, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_count(q, &total));
    TEST_ASSERT_EQ_INT(state, 0, total);

    /* OR before any WHERE predicate latches CSQLITE_ERR_STATE */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_or_where(q, "id", CSQLITE_OP_EQ, csqlite_int(1)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_status(q));
    /* Subsequent valid-looking calls preserve sticky error and fail execution. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_limit(q, 5));
    TEST_ASSERT(state, csqlite_query_sql(q) == NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_each_on(conn, q, on_collect_user, &res));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_count_on(conn, q, &total));
    csqlite_query_free(q);

    /* Negative limit and offset latch CSQLITE_ERR_RANGE */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_limit(q, -1));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_query_status(q));
    csqlite_query_free(q);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_offset(q, -5));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_query_status(q));
    csqlite_query_free(q);

    /* Invalid enum values */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_order_by(q, "id", (csqlite_sort_dir)99));
    csqlite_query_free(q);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_each_on(conn, q, NULL, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_count_on(conn, q, NULL));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}


static void test_execution_argument_errors_recoverable(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = csqlite_query_select("t");
    int64_t count = -1;
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "CREATE TABLE t(id INTEGER)"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_each_on(conn, q, NULL, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_count_on(conn, q, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_status(q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &count));
    TEST_ASSERT_EQ_INT(state, 0, count);
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

void register_query_select_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "query_select");
    TEST_RUN(state, test_execution_argument_errors_recoverable);
    TEST_RUN(state, test_select_sql_generation_and_clauses);
    TEST_RUN(state, test_select_exec_filter_sort_paginate);
    TEST_RUN(state, test_select_join_and_null_predicates);
    TEST_RUN(state, test_select_default_connection_and_row_accessors);
    TEST_RUN(state, test_select_empty_result_and_early_abort);
    TEST_RUN(state, test_select_sql_injection_blocked);
    TEST_RUN(state, test_select_error_paths_and_sticky_status);
}
