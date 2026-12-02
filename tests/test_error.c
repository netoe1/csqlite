#include "csqlite/error.h"
#include "test_harness.h"

static void test_status_ok_is_zero(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_INT(state, 0, CSQLITE_OK);
    TEST_ASSERT_EQ_STR(state, "ok", csqlite_status_str(CSQLITE_OK));
}

static void test_status_known_error_strings(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_STR(state, "invalid argument",
                       csqlite_status_str(CSQLITE_ERR_INVALID_ARG));
    TEST_ASSERT_EQ_STR(state, "out of memory",
                       csqlite_status_str(CSQLITE_ERR_NOMEM));
    TEST_ASSERT_EQ_STR(state, "failed to open database",
                       csqlite_status_str(CSQLITE_ERR_OPEN));
    TEST_ASSERT_EQ_STR(state, "sql error",
                       csqlite_status_str(CSQLITE_ERR_SQL));
    TEST_ASSERT_EQ_STR(state, "constraint violation",
                       csqlite_status_str(CSQLITE_ERR_CONSTRAINT));
    TEST_ASSERT_EQ_STR(state, "not found",
                       csqlite_status_str(CSQLITE_ERR_NOT_FOUND));
    TEST_ASSERT_EQ_STR(state, "invalid state",
                       csqlite_status_str(CSQLITE_ERR_STATE));
    TEST_ASSERT_EQ_STR(state, "value out of range",
                       csqlite_status_str(CSQLITE_ERR_RANGE));
    TEST_ASSERT_EQ_STR(state, "i/o error",
                       csqlite_status_str(CSQLITE_ERR_IO));
    TEST_ASSERT_EQ_STR(state, "internal error",
                       csqlite_status_str(CSQLITE_ERR_INTERNAL));
}

static void test_status_unknown_values(csqlite_test_state *state)
{
    TEST_ASSERT_EQ_STR(state, "unknown error",
                       csqlite_status_str((csqlite_status)-1));
    TEST_ASSERT_EQ_STR(state, "unknown error",
                       csqlite_status_str((csqlite_status)999));
}

void register_error_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "error");
    TEST_RUN(state, test_status_ok_is_zero);
    TEST_RUN(state, test_status_known_error_strings);
    TEST_RUN(state, test_status_unknown_values);
}
