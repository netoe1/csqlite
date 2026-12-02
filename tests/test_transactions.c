#include "csqlite/connection.h"
#include "test_harness.h"

static void test_transaction_commit_persists(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    st = csqlite_begin(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, csqlite_in_transaction(conn));

    st = csqlite_exec(conn, "INSERT INTO notes (body) VALUES ('committed');");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_commit(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    /* Deleting the row confirms it persisted after commit. */
    st = csqlite_exec(conn, "DELETE FROM notes WHERE body = 'committed';");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_transaction_rollback_reverts(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_begin(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "INSERT INTO notes (body) VALUES ('temporary');");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_rollback(conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    /* No rows should remain after rollback. */
    st = csqlite_exec(conn, "DELETE FROM notes;");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_transaction_invalid_state(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_commit(conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_rollback(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_begin(conn));
    /* Nested begin must fail cleanly while preserving the active transaction. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_begin(conn));
    TEST_ASSERT(state, csqlite_in_transaction(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_rollback(conn));
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_transaction_null_args(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_begin(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_commit(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_rollback(NULL));
    TEST_ASSERT(state, !csqlite_in_transaction(NULL));
}

void register_transaction_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "transactions");
    TEST_RUN(state, test_transaction_commit_persists);
    TEST_RUN(state, test_transaction_rollback_reverts);
    TEST_RUN(state, test_transaction_invalid_state);
    TEST_RUN(state, test_transaction_null_args);
}
