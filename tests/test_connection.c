#include "csqlite/connection.h"
#include "test_harness.h"

static void test_open_memory_exec_and_close(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, conn != NULL);

    st = csqlite_exec(conn,
                      "CREATE TABLE items ("
                      "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                      "name TEXT NOT NULL"
                      ");");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "INSERT INTO items (name) VALUES ('widget');");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 1, csqlite_last_insert_rowid(conn));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));

    st = csqlite_close(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
}

static void test_foreign_keys_enforced(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn,
                      "CREATE TABLE parents (id INTEGER PRIMARY KEY);"
                      "CREATE TABLE children ("
                      "id INTEGER PRIMARY KEY, "
                      "parent_id INTEGER NOT NULL REFERENCES parents(id)"
                      ");");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "INSERT INTO children (parent_id) VALUES (999);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, st);

    st = csqlite_close(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
}

static void test_open_invalid_args_and_path(csqlite_test_state *state)
{
    csqlite_conn *conn = (csqlite_conn *)(void *)0x1;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(NULL, &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, st);
    TEST_ASSERT(state, conn == NULL);

    conn = (csqlite_conn *)(void *)0x1;
    st = csqlite_open("", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, st);
    TEST_ASSERT(state, conn == NULL);

    st = csqlite_open(":memory:", NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, st);

    conn = (csqlite_conn *)(void *)0x1;
    st = csqlite_open("/nonexistent_dir_csqlite_test/db.sqlite", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_OPEN, st);
    TEST_ASSERT(state, conn == NULL);
}

static void test_exec_errors_and_last_error(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    const char *errmsg = NULL;
    csqlite_status st = CSQLITE_OK;

    TEST_ASSERT_EQ_STR(state, "no active connection", csqlite_last_error(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_exec(NULL, "SELECT 1;"));

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_exec(conn, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_exec(conn, ""));

    st = csqlite_exec(conn, "THIS IS NOT VALID SQL;");
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, st);

    errmsg = csqlite_last_error(conn);
    TEST_ASSERT(state, errmsg != NULL && errmsg[0] != '\0');

    st = csqlite_close(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
}

static void test_null_safe_helpers(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(NULL));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_last_insert_rowid(NULL));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(NULL));
}

static void test_default_connect_and_disconnect(csqlite_test_state *state)
{
    csqlite_status st = CSQLITE_OK;
    const char *errmsg = NULL;

    TEST_ASSERT(state, csqlite_default_conn() == NULL);
    TEST_ASSERT_EQ_STR(state, "no active connection", csqlite_error());
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());

    st = csqlite_connect(":memory:");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, csqlite_default_conn() != NULL);

    /* Calling connect while already connected must return CSQLITE_ERR_STATE. */
    st = csqlite_connect(":memory:");
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, st);
    TEST_ASSERT(state, csqlite_default_conn() != NULL);

    st = csqlite_exec(csqlite_default_conn(), "INVALID SQL;");
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, st);
    errmsg = csqlite_error();
    TEST_ASSERT(state, errmsg != NULL && errmsg[0] != '\0');

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
    TEST_ASSERT(state, csqlite_default_conn() == NULL);

    /* Disconnecting twice must be a safe no-op. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_default_connect_invalid_args_and_close_sync(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_connect(NULL));
    TEST_ASSERT(state, csqlite_default_conn() == NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_connect(""));
    TEST_ASSERT(state, csqlite_default_conn() == NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_OPEN,
                       csqlite_connect("/nonexistent_dir_csqlite_test/db.sqlite"));
    TEST_ASSERT(state, csqlite_default_conn() == NULL);

    /* Direct csqlite_close(csqlite_default_conn()) must clear default handle. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT(state, csqlite_default_conn() != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(csqlite_default_conn()));
    TEST_ASSERT(state, csqlite_default_conn() == NULL);
}

static void test_strict_sql_quotes(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "SELECT 'literal'"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, csqlite_exec(conn, "SELECT \"literal\""));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL,
                       csqlite_exec(conn, "CREATE TABLE t AS SELECT \"literal\""));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

void register_connection_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "connection");
    TEST_RUN(state, test_open_memory_exec_and_close);
    TEST_RUN(state, test_foreign_keys_enforced);
    TEST_RUN(state, test_open_invalid_args_and_path);
    TEST_RUN(state, test_exec_errors_and_last_error);
    TEST_RUN(state, test_null_safe_helpers);
    TEST_RUN(state, test_default_connect_and_disconnect);
    TEST_RUN(state, test_default_connect_invalid_args_and_close_sync);
    TEST_RUN(state, test_strict_sql_quotes);
}
