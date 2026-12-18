#include "sql_buf.h"
#include "test_harness.h"

static void test_sql_buf_empty_and_growth(csqlite_test_state *state)
{
    csqlite_sql_buf buf;
    int i = 0;

    csqlite_sql_buf_init(&buf);
    TEST_ASSERT_EQ_STR(state, "", csqlite_sql_buf_str(&buf));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_sql_buf_len(&buf));

    /* Append enough text to trigger multiple geometric reallocations (> 256 bytes). */
    for (i = 0; i < 40; i++) {
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                           csqlite_sql_buf_append(&buf, "0123456789"));
    }

    TEST_ASSERT_EQ_INT(state, 400, csqlite_sql_buf_len(&buf));
    TEST_ASSERT_EQ_INT(state, 400, strlen(csqlite_sql_buf_str(&buf)));
    TEST_ASSERT(state, strncmp(csqlite_sql_buf_str(&buf), "0123456789", 10) == 0);

    csqlite_sql_buf_destroy(&buf);
    TEST_ASSERT_EQ_STR(state, "", csqlite_sql_buf_str(&buf));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_sql_buf_len(&buf));
}

static void test_sql_buf_empty_append_and_char(csqlite_test_state *state)
{
    csqlite_sql_buf buf;

    csqlite_sql_buf_init(&buf);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sql_buf_append(&buf, ""));
    TEST_ASSERT_EQ_STR(state, "", csqlite_sql_buf_str(&buf));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_sql_buf_len(&buf));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sql_buf_append(&buf, "SELECT "));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sql_buf_append_char(&buf, '*'));
    TEST_ASSERT_EQ_STR(state, "SELECT *", csqlite_sql_buf_str(&buf));
    TEST_ASSERT_EQ_INT(state, 8, csqlite_sql_buf_len(&buf));

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_char(&buf, '\0'));
    TEST_ASSERT_EQ_STR(state, "SELECT *", csqlite_sql_buf_str(&buf));

    csqlite_sql_buf_destroy(&buf);
}

static void test_ident_validation_rules(csqlite_test_state *state)
{
    char max_ident[CSQLITE_IDENT_MAX_LEN + 1];
    char too_long[CSQLITE_IDENT_MAX_LEN + 2];

    memset(max_ident, 'a', CSQLITE_IDENT_MAX_LEN);
    max_ident[CSQLITE_IDENT_MAX_LEN] = '\0';

    memset(too_long, 'a', CSQLITE_IDENT_MAX_LEN + 1);
    too_long[CSQLITE_IDENT_MAX_LEN + 1] = '\0';

    /* Valid identifiers */
    TEST_ASSERT(state, csqlite_ident_is_valid("users"));
    TEST_ASSERT(state, csqlite_ident_is_valid("_id"));
    TEST_ASSERT(state, csqlite_ident_is_valid("user_name_2"));
    TEST_ASSERT(state, csqlite_ident_is_valid("TableA"));
    TEST_ASSERT(state, csqlite_ident_is_valid(max_ident));

    /* Invalid / injection-like identifiers */
    TEST_ASSERT(state, !csqlite_ident_is_valid(NULL));
    TEST_ASSERT(state, !csqlite_ident_is_valid(""));
    TEST_ASSERT(state, !csqlite_ident_is_valid("123abc"));
    TEST_ASSERT(state, !csqlite_ident_is_valid(too_long));
    TEST_ASSERT(state, !csqlite_ident_is_valid("user name"));
    TEST_ASSERT(state, !csqlite_ident_is_valid("\"users\""));
    TEST_ASSERT(state, !csqlite_ident_is_valid("users; DROP TABLE x"));
    TEST_ASSERT(state, !csqlite_ident_is_valid("users--"));
    TEST_ASSERT(state, !csqlite_ident_is_valid("users.id"));
}

static void test_append_quoted_and_qualified_ident(csqlite_test_state *state)
{
    csqlite_sql_buf buf;

    csqlite_sql_buf_init(&buf);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append(&buf, "SELECT "));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append_qualified_ident(&buf, "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append(&buf, " FROM "));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append_ident(&buf, "users"));
    TEST_ASSERT_EQ_STR(state, "SELECT \"users\".\"id\" FROM \"users\"",
                       csqlite_sql_buf_str(&buf));

    /* Unqualified identifier passed to append_qualified_ident() must work identically. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append(&buf, " ORDER BY "));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_sql_buf_append_qualified_ident(&buf, "id"));
    TEST_ASSERT_EQ_STR(state,
                       "SELECT \"users\".\"id\" FROM \"users\" ORDER BY \"id\"",
                       csqlite_sql_buf_str(&buf));

    /* Invalid or NULL qualified identifiers must fail without mutating the buffer. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(&buf, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(&buf, ".id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(&buf, "users."));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(&buf, "a.b.c"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(&buf, "users.id;--"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_ident(&buf, "bad;ident"));

    TEST_ASSERT_EQ_STR(state,
                       "SELECT \"users\".\"id\" FROM \"users\" ORDER BY \"id\"",
                       csqlite_sql_buf_str(&buf));

    csqlite_sql_buf_destroy(&buf);
}

static void test_sql_buf_null_safety_and_idempotent_destroy(csqlite_test_state *state)
{
    csqlite_sql_buf buf;

    csqlite_sql_buf_init(NULL);
    csqlite_sql_buf_destroy(NULL);
    TEST_ASSERT_EQ_STR(state, "", csqlite_sql_buf_str(NULL));
    TEST_ASSERT_EQ_INT(state, 0, csqlite_sql_buf_len(NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append(NULL, "abc"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_ident(NULL, "users"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append_qualified_ident(NULL, "users.id"));

    csqlite_sql_buf_init(&buf);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_sql_buf_append(&buf, NULL));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sql_buf_append(&buf, "ok"));

    /* Double destroy must be safe and leak-free. */
    csqlite_sql_buf_destroy(&buf);
    csqlite_sql_buf_destroy(&buf);
}

void register_sql_buf_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "sql_buf");
    TEST_RUN(state, test_sql_buf_empty_and_growth);
    TEST_RUN(state, test_sql_buf_empty_append_and_char);
    TEST_RUN(state, test_ident_validation_rules);
    TEST_RUN(state, test_append_quoted_and_qualified_ident);
    TEST_RUN(state, test_sql_buf_null_safety_and_idempotent_destroy);
}
