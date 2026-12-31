#include "csqlite/csqlite.h"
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

static csqlite_status cb_insert_ok(csqlite_conn *conn, void *ctx)
{
    int *saw_active_tx = (int *)ctx;

    if (saw_active_tx != NULL) {
        *saw_active_tx = csqlite_in_transaction(conn) ? 1 : 0;
    }

    return csqlite_exec(conn, "INSERT INTO notes (body) VALUES ('via_cb');");
}

static csqlite_status cb_insert_then_fail(csqlite_conn *conn, void *ctx)
{
    csqlite_status st = CSQLITE_OK;
    (void)ctx;

    st = csqlite_exec(conn, "INSERT INTO notes (body) VALUES ('rolled_back');");
    if (st != CSQLITE_OK) {
        return st;
    }

    return CSQLITE_ERR_RANGE;
}

static csqlite_status cb_nested_tx_attempt(csqlite_conn *conn, void *ctx)
{
    csqlite_status *nested_status = (csqlite_status *)ctx;
    (void)conn;

    *nested_status = csqlite_transaction(cb_insert_ok, NULL);
    return CSQLITE_OK;
}

static void test_transaction_null_args(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_begin(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_commit(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_rollback(NULL));
    TEST_ASSERT(state, !csqlite_in_transaction(NULL));
}

static void test_transaction_callback_commits_on_ok(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;
    int saw_active_tx = 0;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_transaction_on(conn, cb_insert_ok, &saw_active_tx);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 1, saw_active_tx);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    st = csqlite_exec(conn, "DELETE FROM notes WHERE body = 'via_cb';");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_transaction_callback_rolls_back_on_error(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_open(":memory:", &conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    st = csqlite_transaction_on(conn, cb_insert_then_fail, NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, st);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    st = csqlite_exec(conn, "DELETE FROM notes;");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_transaction_default_connection_and_errors(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_status nested_status = CSQLITE_OK;
    csqlite_status st = CSQLITE_OK;

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_transaction(NULL, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_transaction(cb_insert_ok, NULL));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    conn = csqlite_default_conn();
    TEST_ASSERT(state, conn != NULL);

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_transaction_on(NULL, cb_insert_ok, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_transaction_on(conn, NULL, NULL));

    st = csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, st);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_transaction(cb_insert_ok, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn, "DELETE FROM notes WHERE body = 'via_cb';"));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_transaction(cb_nested_tx_attempt, &nested_status));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, nested_status);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static csqlite_status insert_orphan(csqlite_conn *conn, void *ctx)
{
    (void)ctx;
    return csqlite_exec(conn, "INSERT INTO child VALUES(1)");
}

static void test_deferred_commit_rollback(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "CREATE TABLE parent(id INTEGER PRIMARY KEY);"
        "CREATE TABLE child(pid REFERENCES parent(id) DEFERRABLE INITIALLY DEFERRED);"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT,
                       csqlite_transaction_on(conn, insert_orphan, NULL));
    TEST_ASSERT(state, strstr(csqlite_last_error(conn), "FOREIGN KEY") != NULL);
    TEST_ASSERT(state, !csqlite_in_transaction(conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "DELETE FROM child"));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(conn));
    TEST_ASSERT(state, strstr(csqlite_last_error(conn), "FOREIGN KEY") == NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static csqlite_status try_close(csqlite_conn *conn, void *ctx)
{
    csqlite_status st = ctx == NULL ? csqlite_close(conn) : csqlite_disconnect();
    return st == CSQLITE_ERR_STATE ? CSQLITE_OK : CSQLITE_ERR_INTERNAL;
}

static void test_reject_callback_close(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_transaction_on(conn, try_close, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    conn = csqlite_default_conn();
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_transaction(try_close, &conn));
    TEST_ASSERT(state, csqlite_default_conn() == conn);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}


static csqlite_status try_transaction_control(csqlite_conn *conn, void *ctx)
{
    (void)ctx;
    if (csqlite_exec(conn, "INSERT INTO notes VALUES(1)") != CSQLITE_OK ||
        csqlite_commit(conn) != CSQLITE_ERR_STATE ||
        csqlite_rollback(conn) != CSQLITE_ERR_STATE ||
        csqlite_begin(conn) != CSQLITE_ERR_STATE ||
        csqlite_exec(conn, "INSERT INTO notes VALUES(2); END") != CSQLITE_ERR_STATE ||
        csqlite_exec(conn, "SAVEPOINT nested") != CSQLITE_ERR_STATE ||
        !csqlite_in_transaction(conn)) {
        return CSQLITE_ERR_INTERNAL;
    }
    return CSQLITE_ERR_RANGE;
}

static csqlite_status try_after_auto_rollback(csqlite_conn *conn, void *ctx)
{
    (void)ctx;
    if (csqlite_exec(conn, "INSERT INTO notes VALUES(1)") != CSQLITE_OK ||
        csqlite_exec(conn, "INSERT OR ROLLBACK INTO notes VALUES(1)") != CSQLITE_ERR_CONSTRAINT ||
        csqlite_in_transaction(conn) ||
        csqlite_exec(conn, "INSERT INTO notes VALUES(2)") != CSQLITE_ERR_STATE) {
        return CSQLITE_ERR_INTERNAL;
    }
    csqlite_query *q = csqlite_query_insert("notes");
    if (q == NULL) {
        return CSQLITE_ERR_NOMEM;
    }
    csqlite_status st = csqlite_query_set(q, "id", csqlite_int(3));
    if (st == CSQLITE_OK) {
        st = csqlite_query_exec_on(conn, q);
    }
    csqlite_query_free(q);
    return st == CSQLITE_ERR_STATE ? CSQLITE_ERR_CONSTRAINT : CSQLITE_ERR_INTERNAL;
}

static void test_callback_transaction_control(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "CREATE TABLE notes(id INTEGER PRIMARY KEY)"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_transaction_on(conn, try_transaction_control, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "DELETE FROM notes"));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_transaction_on(conn, try_after_auto_rollback, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "DELETE FROM notes"));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_changes(conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

void register_transaction_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "transactions");
    TEST_RUN(state, test_callback_transaction_control);
    TEST_RUN(state, test_transaction_commit_persists);
    TEST_RUN(state, test_transaction_rollback_reverts);
    TEST_RUN(state, test_transaction_invalid_state);
    TEST_RUN(state, test_transaction_null_args);
    TEST_RUN(state, test_transaction_callback_commits_on_ok);
    TEST_RUN(state, test_transaction_callback_rolls_back_on_error);
    TEST_RUN(state, test_transaction_default_connection_and_errors);
    TEST_RUN(state, test_deferred_commit_rollback);
    TEST_RUN(state, test_reject_callback_close);
}
