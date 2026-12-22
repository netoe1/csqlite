#include "test_harness.h"

void register_error_tests(csqlite_test_state *state);
void register_connection_tests(csqlite_test_state *state);
void register_transaction_tests(csqlite_test_state *state);
void register_sql_buf_tests(csqlite_test_state *state);
void register_stmt_tests(csqlite_test_state *state);
void register_query_select_tests(csqlite_test_state *state);
void register_query_write_tests(csqlite_test_state *state);
void register_schema_tests(csqlite_test_state *state);
void register_schema_ddl_tests(csqlite_test_state *state);
void register_orm_tests(csqlite_test_state *state);

int main(int argc, char **argv)
{
    csqlite_test_state state = {0};
    int passed = 0;

    state.program_name = (argc > 0 && argv[0] != NULL) ? argv[0] : "test_runner";
    state.current_suite = "main";
    state.current_test = "init";

    console_info("[%s] starting automated regression test suite",
                 state.program_name);

    register_error_tests(&state);
    register_connection_tests(&state);
    register_transaction_tests(&state);
    register_sql_buf_tests(&state);
    register_stmt_tests(&state);
    register_query_select_tests(&state);
    register_query_write_tests(&state);
    register_schema_tests(&state);
    register_schema_ddl_tests(&state);
    register_orm_tests(&state);

    passed = state.tests_run - state.tests_failed;
    if (state.tests_failed == 0) {
        console_success("[%s] summary: %d run, %d passed, 0 failed",
                        state.program_name, state.tests_run, passed);
        return 0;
    }

    console_error("[%s] summary: %d run, %d passed, %d failed",
                  state.program_name, state.tests_run, passed,
                  state.tests_failed);
    return 1;
}
