#include <string.h>

#include "csqlite/query.h"
#include "test_harness.h"

typedef struct write_row_snapshot {
    int count;
    int64_t id;
    char name[64];
    int64_t score_int;
    double score_real;
    bool bio_is_null;
    unsigned char raw[8];
    size_t raw_size;
} write_row_snapshot;

static csqlite_status on_snapshot_row(const csqlite_row *row, void *ctx)
{
    write_row_snapshot *snap = (write_row_snapshot *)ctx;
    const char *name = csqlite_row_text(row, 1);
    const void *blob = NULL;

    snap->count++;
    snap->id = csqlite_row_int(row, 0);
    (void)snprintf(snap->name, sizeof(snap->name), "%s",
                   name != NULL ? name : "");
    snap->bio_is_null = csqlite_row_is_null(row, 2);
    snap->score_int = csqlite_row_int(row, 3);
    snap->score_real = csqlite_row_real(row, 4);

    blob = csqlite_row_blob(row, 5, &snap->raw_size);
    if (blob != NULL && snap->raw_size > 0 &&
        snap->raw_size <= sizeof(snap->raw)) {
        memcpy(snap->raw, blob, snap->raw_size);
    }

    return CSQLITE_OK;
}

static void test_write_sql_generation(csqlite_test_state *state)
{
    csqlite_query *q = NULL;

    /* INSERT SQL */
    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_text("Alice")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(28)));
    TEST_ASSERT_EQ_STR(state,
                       "INSERT INTO \"users\" (\"name\", \"age\") VALUES (?, ?)",
                       csqlite_query_sql(q));
    TEST_ASSERT_EQ_INT(state, 2, csqlite_query_param_count(q));
    csqlite_query_free(q);

    /* Filtered UPDATE SQL */
    q = csqlite_query_update("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "age", csqlite_int(29)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "id", csqlite_int(1)));
    TEST_ASSERT_EQ_STR(state,
                       "UPDATE \"users\" SET \"age\" = ? WHERE \"id\" = ?",
                       csqlite_query_sql(q));
    TEST_ASSERT_EQ_INT(state, 2, csqlite_query_param_count(q));
    csqlite_query_free(q);

    /* Unfiltered UPDATE SQL with explicit opt-in */
    q = csqlite_query_update("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "active", csqlite_int(0)));
    TEST_ASSERT(state, csqlite_query_sql(q) == NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_status(q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_allow_unfiltered(q));
    TEST_ASSERT_EQ_STR(state, "UPDATE \"users\" SET \"active\" = ?",
                       csqlite_query_sql(q));
    csqlite_query_free(q);

    /* Filtered and unfiltered DELETE SQL */
    q = csqlite_query_delete("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "id", csqlite_int(7)));
    TEST_ASSERT_EQ_STR(state, "DELETE FROM \"users\" WHERE \"id\" = ?",
                       csqlite_query_sql(q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_query_param_count(q));
    csqlite_query_free(q);

    q = csqlite_query_delete("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT(state, csqlite_query_sql(q) == NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_allow_unfiltered(q));
    TEST_ASSERT_EQ_STR(state, "DELETE FROM \"users\"", csqlite_query_sql(q));
    csqlite_query_free(q);
}

static void test_insert_exec_rowid_and_types(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    csqlite_query *sel = NULL;
    write_row_snapshot snap = {0};
    const unsigned char payload[4] = {0xAA, 0x00, 0xBB, 0x11};
    double diff = 0.0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE profiles ("
                                    "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                                    "name TEXT NOT NULL, "
                                    "bio TEXT, "
                                    "score_int INTEGER, "
                                    "score_real REAL, "
                                    "raw BLOB);"));

    q = csqlite_query_insert("profiles");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "name", csqlite_text("Alice")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "bio", csqlite_null()));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "score_int", csqlite_int(4200000000LL)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "score_real", csqlite_real(12.5)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "raw",
                                         csqlite_blob(payload, sizeof(payload))));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_last_insert_rowid(conn));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));
    csqlite_query_free(q);

    sel = csqlite_query_select("profiles");
    TEST_ASSERT(state, sel != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, sel, on_snapshot_row, &snap));
    TEST_ASSERT_EQ_INT(state, 1, snap.count);
    TEST_ASSERT_EQ_INT(state, 1, snap.id);
    TEST_ASSERT_EQ_STR(state, "Alice", snap.name);
    TEST_ASSERT(state, snap.bio_is_null);
    TEST_ASSERT_EQ_INT(state, 4200000000LL, snap.score_int);
    diff = snap.score_real - 12.5;
    if (diff < 0.0) {
        diff = -diff;
    }
    TEST_ASSERT(state, diff < 1e-9);
    TEST_ASSERT_EQ_INT(state, 4, snap.raw_size);
    TEST_ASSERT(state, memcmp(snap.raw, payload, sizeof(payload)) == 0);

    csqlite_query_free(sel);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_update_exec_and_where_before_set_order(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *upd = NULL;
    csqlite_query *sel = NULL;
    write_row_snapshot snap = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE profiles ("
                                    "id INTEGER PRIMARY KEY, "
                                    "name TEXT NOT NULL, "
                                    "bio TEXT, "
                                    "score_int INTEGER, "
                                    "score_real REAL, "
                                    "raw BLOB);"
                                    "INSERT INTO profiles (id, name, score_int) VALUES "
                                    "(1, 'Alice', 10), (2, 'Bob', 20), (3, 'Carol', 30);"));

    /* Call WHERE before SET to verify parameter order stays SET then WHERE. */
    upd = csqlite_query_update("profiles");
    TEST_ASSERT(state, upd != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(upd, "id", csqlite_int(2)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(upd, "name", csqlite_text("Bob Updated")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(upd, "score_int", csqlite_int(99)));
    TEST_ASSERT_EQ_INT(state, 3, csqlite_query_param_count(upd));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, upd));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));
    csqlite_query_free(upd);

    sel = csqlite_query_select("profiles");
    TEST_ASSERT(state, sel != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(sel, "id", csqlite_int(2)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_each_on(conn, sel, on_snapshot_row, &snap));
    TEST_ASSERT_EQ_INT(state, 1, snap.count);
    TEST_ASSERT_EQ_STR(state, "Bob Updated", snap.name);
    TEST_ASSERT_EQ_INT(state, 99, snap.score_int);
    csqlite_query_free(sel);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_delete_exec_filtered_and_unfiltered_guard(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *upd = NULL;
    csqlite_query *del = NULL;
    csqlite_query *sel = NULL;
    int64_t remaining = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn,
                                    "CREATE TABLE items (id INTEGER PRIMARY KEY, tag TEXT);"
                                    "INSERT INTO items VALUES (1, 'a'), (2, 'b'), (3, 'b');"));

    /* Unfiltered UPDATE and DELETE must fail safely before allow_unfiltered(). */
    upd = csqlite_query_update("items");
    TEST_ASSERT(state, upd != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(upd, "tag", csqlite_text("z")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_exec_on(conn, upd));

    del = csqlite_query_delete("items");
    TEST_ASSERT(state, del != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_exec_on(conn, del));

    sel = csqlite_query_select("items");
    TEST_ASSERT(state, sel != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, sel, &remaining));
    TEST_ASSERT_EQ_INT(state, 3, remaining);

    /* Adding WHERE after rejected unfiltered exec must still work. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(del, "tag", csqlite_text("b")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, del));
    TEST_ASSERT_EQ_INT(state, 2, csqlite_changes(conn));
    csqlite_query_free(del);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, sel, &remaining));
    TEST_ASSERT_EQ_INT(state, 1, remaining);

    /* Opting into unfiltered UPDATE and DELETE affects remaining rows intentionally. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_allow_unfiltered(upd));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, upd));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));
    csqlite_query_free(upd);

    del = csqlite_query_delete("items");
    TEST_ASSERT(state, del != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_allow_unfiltered(del));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, del));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));
    csqlite_query_free(del);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, sel, &remaining));
    TEST_ASSERT_EQ_INT(state, 0, remaining);
    csqlite_query_free(sel);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_write_default_connection_and_constraints(csqlite_test_state *state)
{
    csqlite_query *q = NULL;
    csqlite_query *sel = NULL;
    int64_t total = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(csqlite_default_conn(),
                                    "CREATE TABLE users ("
                                    "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                                    "email TEXT NOT NULL UNIQUE);"));

    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("a@b.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_last_insert_rowid(csqlite_default_conn()));

    /* Second insert of same UNIQUE email must return CSQLITE_ERR_CONSTRAINT. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_query_exec(q));
    csqlite_query_free(q);

    q = csqlite_query_update("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("new@b.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "id", csqlite_int(1)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(csqlite_default_conn()));
    csqlite_query_free(q);

    q = csqlite_query_delete("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "email", csqlite_text("new@b.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(csqlite_default_conn()));
    csqlite_query_free(q);

    sel = csqlite_query_select("users");
    TEST_ASSERT(state, sel != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count(sel, &total));
    TEST_ASSERT_EQ_INT(state, 0, total);
    csqlite_query_free(sel);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_write_sql_injection_blocked(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    csqlite_query *sel = NULL;
    int64_t total = 0;
    const char *evil = "x'); DROP TABLE notes; --";

    TEST_ASSERT(state, csqlite_query_insert(NULL) == NULL);
    TEST_ASSERT(state, csqlite_query_update("bad;table") == NULL);
    TEST_ASSERT(state, csqlite_query_delete("bad--") == NULL);

    q = csqlite_query_insert("notes");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_set(q, "notes.body", csqlite_text("hi")));
    csqlite_query_free(q);

    q = csqlite_query_update("notes");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_set(q, "body = 1; --", csqlite_text("hi")));
    csqlite_query_free(q);

    /* Injection payload in value is safely bound as literal text. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_exec(conn, "CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT);"));

    q = csqlite_query_insert("notes");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "body", csqlite_text(evil)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    sel = csqlite_query_select("notes");
    TEST_ASSERT(state, sel != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(sel, "body", csqlite_text(evil)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, sel, &total));
    TEST_ASSERT_EQ_INT(state, 1, total);
    csqlite_query_free(sel);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static csqlite_status dummy_row_cb(const csqlite_row *row, void *ctx)
{
    (void)row;
    (void)ctx;
    return CSQLITE_OK;
}

static void test_write_invalid_states_and_kind_guards(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    int64_t total = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_exec(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_exec_on(NULL, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_set(NULL, "a", csqlite_int(1)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_query_allow_unfiltered(NULL));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));

    /* Disconnected default connection */
    q = csqlite_query_delete("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_allow_unfiltered(q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_exec(q));
    csqlite_query_free(q);

    /* Empty INSERT and UPDATE fail with CSQLITE_ERR_STATE without poisoning status. */
    q = csqlite_query_insert("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT(state, csqlite_query_sql(q) == NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_exec_on(conn, q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_status(q));
    /* Write query rejected by SELECT execution helpers. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_each_on(conn, q, dummy_row_cb, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_count_on(conn, q, &total));
    /* WHERE and allow_unfiltered rejected on INSERT. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_where_eq(q, "id", csqlite_int(1)));
    csqlite_query_free(q);

    q = csqlite_query_insert("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_allow_unfiltered(q));
    csqlite_query_free(q);

    /* SELECT rejects write-only APIs and exec. */
    q = csqlite_query_select("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_exec_on(conn, q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_set(q, "id", csqlite_int(1)));
    csqlite_query_free(q);

    q = csqlite_query_select("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_allow_unfiltered(q));
    csqlite_query_free(q);

    /* DELETE rejects set() and SELECT-only clauses. */
    q = csqlite_query_delete("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_query_set(q, "id", csqlite_int(1)));
    csqlite_query_free(q);

    q = csqlite_query_delete("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_query_column(q, "id"));
    csqlite_query_free(q);

    q = csqlite_query_update("items");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE, csqlite_limit(q, 5));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_unknown_column_preserves_rows(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "CREATE TABLE t (id INTEGER); INSERT INTO t VALUES (1), (2);"));

    q = csqlite_query_select("t");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "typo"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL,
                       csqlite_query_each_on(conn, q, dummy_row_cb, NULL));
    csqlite_query_free(q);

    q = csqlite_query_update("t");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "id", csqlite_int(0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_is_not_null(q, "typo"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    q = csqlite_query_delete("t");
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_is_not_null(q, "typo"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL, csqlite_query_exec_on(conn, q));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "DELETE FROM t WHERE id IN (1,2)"));
    TEST_ASSERT_EQ_INT(state, 2, csqlite_changes(conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}


static void test_duplicate_assignments_and_execution_args(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, "CREATE TABLE t(age INTEGER)"));
    q = csqlite_query_insert("t");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "age", csqlite_int(20)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_exec_on(NULL, q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_status(q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec_on(conn, q));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_set(q, "AGE", csqlite_int(30)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_status(q));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_query_param_count(q));
    csqlite_query_free(q);
    q = csqlite_query_update("t");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "Age", csqlite_int(20)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_set(q, "age", csqlite_int(30)));
    TEST_ASSERT_EQ_INT(state, 1, csqlite_query_param_count(q));
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

void register_query_write_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "query_write");
    TEST_RUN(state, test_duplicate_assignments_and_execution_args);
    TEST_RUN(state, test_write_sql_generation);
    TEST_RUN(state, test_insert_exec_rowid_and_types);
    TEST_RUN(state, test_update_exec_and_where_before_set_order);
    TEST_RUN(state, test_delete_exec_filtered_and_unfiltered_guard);
    TEST_RUN(state, test_write_default_connection_and_constraints);
    TEST_RUN(state, test_write_sql_injection_blocked);
    TEST_RUN(state, test_write_invalid_states_and_kind_guards);
    TEST_RUN(state, test_unknown_column_preserves_rows);
}
