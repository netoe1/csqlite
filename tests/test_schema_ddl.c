#include <stdint.h>

#include "csqlite/query.h"
#include "csqlite/schema.h"
#include "test_harness.h"

typedef struct ddl_user {
    int64_t id;
    char name[64];
    char email[128];
    int32_t age;
    double score;
    char bio[64];
    bool bio_is_null;
} DdlUser;

typedef struct ddl_post {
    int64_t id;
    int64_t user_id;
    char title[128];
} DdlPost;

CSQLITE_MODEL(DdlUser, "users",
    CSQLITE_PK(DdlUser, id),
    CSQLITE_TEXT(DdlUser, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(DdlUser, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(DdlUser, age, CSQLITE_NOT_NULL),
    CSQLITE_REAL(DdlUser, score, 0),
    CSQLITE_NULLABLE(DdlUser, bio, bio_is_null, CSQLITE_COL_TEXT, 0)
);

CSQLITE_MODEL(DdlPost, "posts",
    CSQLITE_PK(DdlPost, id),
    CSQLITE_FK(DdlPost, user_id, DdlUser, id, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(DdlPost, title, CSQLITE_NOT_NULL)
);

static void test_schema_ddl_sql_generation(csqlite_test_state *state)
{
    char ddl[512];
    char tiny[16] = "dirty";
    csqlite_model invalid_model = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_schema_create_sql(&DdlUser_model, ddl, sizeof(ddl)));
    TEST_ASSERT_EQ_STR(
        state,
        "CREATE TABLE IF NOT EXISTS \"users\" ("
        "\"id\" INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, "
        "\"name\" TEXT NOT NULL, "
        "\"email\" TEXT NOT NULL UNIQUE, "
        "\"age\" INTEGER NOT NULL, "
        "\"score\" REAL, "
        "\"bio\" TEXT)",
        ddl);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_schema_create_sql(&DdlPost_model, ddl, sizeof(ddl)));
    TEST_ASSERT_EQ_STR(
        state,
        "CREATE TABLE IF NOT EXISTS \"posts\" ("
        "\"id\" INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, "
        "\"user_id\" INTEGER NOT NULL REFERENCES \"users\"(\"id\"), "
        "\"title\" TEXT NOT NULL)",
        ddl);

    /* Buffer too small -> CSQLITE_ERR_RANGE and tiny[0] cleared */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_schema_create_sql(&DdlUser_model, tiny, sizeof(tiny)));
    TEST_ASSERT_EQ_INT(state, '\0', tiny[0]);

    /* Invalid args */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_schema_create_sql(&DdlUser_model, NULL, sizeof(ddl)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_schema_create_sql(&DdlUser_model, ddl, 0));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_schema_create_sql(&invalid_model, ddl, sizeof(ddl)));
    TEST_ASSERT_EQ_INT(state, '\0', ddl[0]);
}

static void test_schema_sync_idempotent_and_constraints(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));

    /* Syncing twice must be completely idempotent. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &DdlPost_model));

    /* Insert valid user */
    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_text("Alice")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("alice@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(28)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, q));

    /* UNIQUE constraint enforced on email */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    /* NOT NULL constraint enforced on name */
    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_null()));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("b@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(20)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    /* FOREIGN KEY constraint enforced on posts.user_id */
    q = csqlite_query_insert("posts");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "user_id", csqlite_int(9999)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "title", csqlite_text("Orphan")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_schema_drop_table_on(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    int64_t total = -1;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &DdlUser_model));

    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_text("Bob")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("bob@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(30)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    /* Drop table and verify second drop is idempotent. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_drop_table_on(conn, &DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_drop_table_on(conn, &DdlUser_model));

    /* Querying dropped table fails with CSQLITE_ERR_SQL. */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, csqlite_count_on(conn, q, &total));

    /* Re-syncing recreates a clean empty table. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &total));
    TEST_ASSERT_EQ_INT(state, 0, total);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_schema_default_connection_sync_and_drop(csqlite_test_state *state)
{
    csqlite_query *q = NULL;
    int64_t total = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&DdlUser_model));

    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_text("Carol")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("carol@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(24)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    csqlite_query_free(q);

    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count(q, &total));
    TEST_ASSERT_EQ_INT(state, 1, total);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_drop_table(&DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_schema_ddl_error_paths(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_model invalid_model = {0};

    /* Invalid model must return CSQLITE_ERR_INVALID_ARG even when disconnected. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_sync(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_sync(&invalid_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_drop_table(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_drop_table(&invalid_model));

    /* Valid model on disconnected default connection returns CSQLITE_ERR_STATE. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_sync(&DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_drop_table(&DdlUser_model));

    /* _on variants reject NULL conn and invalid models. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sync_on(NULL, &DdlUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_drop_table_on(NULL, &DdlUser_model));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sync_on(conn, &invalid_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_drop_table_on(conn, &invalid_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

void register_schema_ddl_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "schema_ddl");
    TEST_RUN(state, test_schema_ddl_sql_generation);
    TEST_RUN(state, test_schema_sync_idempotent_and_constraints);
    TEST_RUN(state, test_schema_drop_table_on);
    TEST_RUN(state, test_schema_default_connection_sync_and_drop);
    TEST_RUN(state, test_schema_ddl_error_paths);
}
