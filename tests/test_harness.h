#ifndef CSQLITE_TEST_HARNESS_H
#define CSQLITE_TEST_HARNESS_H

#include <string.h>

#include "console-logger/console-logger-portable.c"

typedef struct csqlite_test_state {
    const char *program_name;
    const char *current_suite;
    const char *current_test;
    int tests_run;
    int tests_failed;
    int current_failed;
} csqlite_test_state;

#define TEST_SUITE_BEGIN(state, suite_name)                                 \
    do {                                                                    \
        (state)->current_suite = (suite_name);                              \
        console_info("[%s] [suite:%s] starting suite",                      \
                     (state)->program_name, (state)->current_suite);        \
    } while (0)

#define TEST_ASSERT(state, cond)                                            \
    do {                                                                    \
        if (!(cond)) {                                                      \
            console_error("[%s] [suite:%s] [test:%s] %s:%d: "               \
                          "assertion failed: %s",                           \
                          (state)->program_name, (state)->current_suite,    \
                          (state)->current_test, __FILE__, __LINE__, #cond);\
            (state)->current_failed = 1;                                    \
            return;                                                         \
        }                                                                   \
    } while (0)

#define TEST_ASSERT_EQ_INT(state, expected, actual)                         \
    do {                                                                    \
        long long _exp = (long long)(expected);                             \
        long long _act = (long long)(actual);                               \
        if (_exp != _act) {                                                 \
            console_error("[%s] [suite:%s] [test:%s] %s:%d: "               \
                          "expected %lld, got %lld (%s)",                   \
                          (state)->program_name, (state)->current_suite,    \
                          (state)->current_test, __FILE__, __LINE__,        \
                          _exp, _act, #actual);                             \
            (state)->current_failed = 1;                                    \
            return;                                                         \
        }                                                                   \
    } while (0)

#define TEST_ASSERT_EQ_STR(state, expected, actual)                         \
    do {                                                                    \
        const char *_exp = (expected);                                      \
        const char *_act = (actual);                                        \
        if (_exp == NULL || _act == NULL || strcmp(_exp, _act) != 0) {      \
            console_error("[%s] [suite:%s] [test:%s] %s:%d: "               \
                          "expected \"%s\", got \"%s\" (%s)",               \
                          (state)->program_name, (state)->current_suite,    \
                          (state)->current_test, __FILE__, __LINE__,        \
                          _exp ? _exp : "(null)",                           \
                          _act ? _act : "(null)",                           \
                          #actual);                                         \
            (state)->current_failed = 1;                                    \
            return;                                                         \
        }                                                                   \
    } while (0)

#define TEST_RUN(state, fn)                                                 \
    do {                                                                    \
        (state)->tests_run++;                                               \
        (state)->current_failed = 0;                                        \
        (state)->current_test = #fn;                                        \
        console_debug("[%s] [suite:%s] [test:%s] running",                  \
                      (state)->program_name, (state)->current_suite,        \
                      (state)->current_test);                               \
        fn((state));                                                        \
        if ((state)->current_failed) {                                      \
            (state)->tests_failed++;                                        \
            console_error("[%s] [suite:%s] [test:%s] FAIL",                 \
                          (state)->program_name, (state)->current_suite,    \
                          (state)->current_test);                           \
        } else {                                                            \
            console_success("[%s] [suite:%s] [test:%s] PASS",               \
                            (state)->program_name, (state)->current_suite,  \
                            (state)->current_test);                         \
        }                                                                   \
    } while (0)

#endif /* CSQLITE_TEST_HARNESS_H */
