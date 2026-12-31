#include <stdint.h>

#include "csqlite/schema.h"
#include "test_harness.h"

typedef struct schema_user {
    int64_t id;
    char name[64];
    char email[128];
    int32_t age;
    double score;
    unsigned char avatar[16];
    char bio[64];
    bool bio_is_null;
} SchemaUser;

typedef struct schema_post {
    int64_t id;
    int64_t user_id;
    char title[128];
} SchemaPost;

CSQLITE_MODEL(SchemaUser, "users",
    CSQLITE_PK(SchemaUser, id),
    CSQLITE_TEXT(SchemaUser, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(SchemaUser, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(SchemaUser, age, CSQLITE_NOT_NULL),
    CSQLITE_REAL(SchemaUser, score, 0),
    CSQLITE_BLOB(SchemaUser, avatar, 0),
    CSQLITE_NULLABLE(SchemaUser, bio, bio_is_null, CSQLITE_COL_TEXT, 0)
);

CSQLITE_MODEL(SchemaPost, "posts",
    CSQLITE_PK(SchemaPost, id),
    CSQLITE_FK(SchemaPost, user_id, SchemaUser, id, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(SchemaPost, title, CSQLITE_NOT_NULL)
);

static void test_schema_valid_declarative_models(csqlite_test_state *state)
{
    const csqlite_column *pk = NULL;
    const csqlite_column *col = NULL;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_model_validate(&SchemaUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_model_validate(&SchemaPost_model));

    TEST_ASSERT_EQ_STR(state, "users", SchemaUser_model.table_name);
    TEST_ASSERT_EQ_INT(state, sizeof(SchemaUser), SchemaUser_model.struct_size);
    TEST_ASSERT_EQ_INT(state, 7, SchemaUser_model.column_count);

    pk = csqlite_model_pk(&SchemaUser_model);
    TEST_ASSERT(state, pk != NULL);
    TEST_ASSERT_EQ_STR(state, "id", pk->name);
    TEST_ASSERT_EQ_INT(state, CSQLITE_COL_INT, pk->type);
    TEST_ASSERT_EQ_INT(state, offsetof(SchemaUser, id), pk->offset);
    TEST_ASSERT_EQ_INT(state, sizeof(int64_t), pk->size);
    TEST_ASSERT_EQ_INT(state, CSQLITE_PRIMARY_KEY | CSQLITE_AUTOINCREMENT, pk->flags);

    col = csqlite_model_find_col(&SchemaUser_model, "bio");
    TEST_ASSERT(state, col != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_COL_TEXT, col->type);
    TEST_ASSERT_EQ_INT(state, offsetof(SchemaUser, bio), col->offset);
    TEST_ASSERT_EQ_INT(state, 64, col->size);
    TEST_ASSERT_EQ_INT(state, offsetof(SchemaUser, bio_is_null), col->null_offset);

    col = csqlite_model_find_col(&SchemaPost_model, "user_id");
    TEST_ASSERT(state, col != NULL);
    TEST_ASSERT_EQ_STR(state, "users", col->fk_table);
    TEST_ASSERT_EQ_STR(state, "id", col->fk_column);

    TEST_ASSERT_EQ_STR(state, "INTEGER", csqlite_col_type_sql(CSQLITE_COL_INT));
    TEST_ASSERT_EQ_STR(state, "REAL", csqlite_col_type_sql(CSQLITE_COL_REAL));
    TEST_ASSERT_EQ_STR(state, "TEXT", csqlite_col_type_sql(CSQLITE_COL_TEXT));
    TEST_ASSERT_EQ_STR(state, "BLOB", csqlite_col_type_sql(CSQLITE_COL_BLOB));
    TEST_ASSERT(state, csqlite_col_type_sql((csqlite_col_type)99) == NULL);
}

static void test_schema_rejects_null_empty_and_invalid_names(csqlite_test_state *state)
{
    csqlite_column valid_cols[1] = { CSQLITE_PK(SchemaUser, id) };
    csqlite_column bad_name_cols[2] = {
        CSQLITE_PK(SchemaUser, id),
        { "bad;name", CSQLITE_COL_TEXT, offsetof(SchemaUser, name),
          sizeof(((SchemaUser *)0)->name), 0U, NULL, NULL, CSQLITE_NO_OFFSET }
    };
    csqlite_model m = {0};

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(NULL));
    TEST_ASSERT(state, csqlite_model_pk(NULL) == NULL);
    TEST_ASSERT(state, csqlite_model_find_col(NULL, "id") == NULL);
    TEST_ASSERT(state, csqlite_model_find_col(&SchemaUser_model, NULL) == NULL);
    TEST_ASSERT(state, csqlite_model_find_col(&SchemaUser_model, "") == NULL);
    TEST_ASSERT(state, csqlite_model_find_col(&SchemaUser_model, "missing") == NULL);

    /* NULL columns */
    m.table_name = "users";
    m.struct_size = sizeof(SchemaUser);
    m.columns = NULL;
    m.column_count = 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
    TEST_ASSERT(state, csqlite_model_pk(&m) == NULL);
    TEST_ASSERT(state, csqlite_model_find_col(&m, "id") == NULL);

    /* Zero column_count */
    m.columns = valid_cols;
    m.column_count = 0U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Zero struct_size */
    m.column_count = 1U;
    m.struct_size = 0U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Invalid / injection table_name */
    m.struct_size = sizeof(SchemaUser);
    m.table_name = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
    m.table_name = "";
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
    m.table_name = "users; DROP TABLE x";
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Invalid column name */
    m.table_name = "users";
    m.columns = bad_name_cols;
    m.column_count = 2U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
}

static void test_schema_rejects_duplicate_columns_ci(csqlite_test_state *state)
{
    csqlite_column exact_dup[3] = {
        CSQLITE_PK(SchemaUser, id),
        CSQLITE_TEXT(SchemaUser, email, 0),
        CSQLITE_TEXT(SchemaUser, email, 0)
    };
    csqlite_column ci_dup[3] = {
        CSQLITE_PK(SchemaUser, id),
        CSQLITE_TEXT(SchemaUser, email, 0),
        { "Email", CSQLITE_COL_TEXT, offsetof(SchemaUser, name),
          sizeof(((SchemaUser *)0)->name), 0U, NULL, NULL, CSQLITE_NO_OFFSET }
    };
    csqlite_model m = { "users", sizeof(SchemaUser), exact_dup, 3U };

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    m.columns = ci_dup;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
}

static void test_schema_rejects_missing_or_multiple_pk_and_bad_autoinc(csqlite_test_state *state)
{
    csqlite_column no_pk[1] = { CSQLITE_TEXT(SchemaUser, name, 0) };
    csqlite_column two_pks[2] = {
        CSQLITE_PK(SchemaUser, id),
        { "email", CSQLITE_COL_INT, offsetof(SchemaUser, age),
          sizeof(int32_t), CSQLITE_COL_PRIMARY_KEY, NULL, NULL, CSQLITE_NO_OFFSET }
    };
    csqlite_column autoinc_no_pk[2] = {
        CSQLITE_PK(SchemaUser, id),
        CSQLITE_INT(SchemaUser, age, CSQLITE_COL_AUTOINCREMENT)
    };
    csqlite_column autoinc_text[1] = {
        CSQLITE_TEXT(SchemaUser, name,
                     CSQLITE_COL_PRIMARY_KEY | CSQLITE_COL_AUTOINCREMENT)
    };
    csqlite_column autoinc_int32[1] = {
        CSQLITE_INT(SchemaUser, age,
                    CSQLITE_COL_PRIMARY_KEY | CSQLITE_COL_AUTOINCREMENT)
    };
    csqlite_model m = { "users", sizeof(SchemaUser), no_pk, 1U };

    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
    TEST_ASSERT(state, csqlite_model_pk(&m) == NULL);

    m.columns = two_pks;
    m.column_count = 2U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    m.columns = autoinc_no_pk;
    m.column_count = 2U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    m.columns = autoinc_text;
    m.column_count = 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    m.columns = autoinc_int32;
    m.column_count = 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
}

static void test_schema_rejects_invalid_offsets_sizes_and_flags(csqlite_test_state *state)
{
    csqlite_column cols[2] = {
        CSQLITE_PK(SchemaUser, id),
        CSQLITE_TEXT(SchemaUser, name, 0)
    };
    csqlite_model m = { "users", sizeof(SchemaUser), cols, 2U };

    /* offset + size > struct_size */
    cols[1].offset = sizeof(SchemaUser) - 2U;
    cols[1].size = 8U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* SIZE_MAX overflow offset */
    cols[1].offset = (size_t)-1;
    cols[1].size = 8U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* TEXT size < 2 */
    cols[1].offset = offsetof(SchemaUser, name);
    cols[1].size = 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* BLOB size < 1 */
    cols[1].type = CSQLITE_COL_BLOB;
    cols[1].size = 0U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* INT invalid size (3) */
    cols[1].type = CSQLITE_COL_INT;
    cols[1].size = 3U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* REAL invalid size (1) */
    cols[1].type = CSQLITE_COL_REAL;
    cols[1].size = 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Unknown enum type */
    cols[1].type = (csqlite_col_type)77;
    cols[1].size = 8U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Unknown flag bits */
    cols[1].type = CSQLITE_COL_TEXT;
    cols[1].size = sizeof(((SchemaUser *)0)->name);
    cols[1].flags = (1U << 15);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
}

static void test_schema_rejects_invalid_fk_and_nullable_combos(csqlite_test_state *state)
{
    csqlite_column cols[2] = {
        CSQLITE_PK(SchemaUser, id),
        CSQLITE_NULLABLE(SchemaUser, bio, bio_is_null, CSQLITE_COL_TEXT, 0)
    };
    csqlite_model m = { "users", sizeof(SchemaUser), cols, 2U };

    /* Half-specified FK: table set, column NULL */
    cols[1].fk_table = "other";
    cols[1].fk_column = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Half-specified FK: table NULL, column set */
    cols[1].fk_table = NULL;
    cols[1].fk_column = "id";
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Invalid FK identifier */
    cols[1].fk_table = "other;DROP";
    cols[1].fk_column = "id";
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Reset FK and test out-of-bounds null_offset */
    cols[1].fk_table = NULL;
    cols[1].fk_column = NULL;
    cols[1].null_offset = sizeof(SchemaUser);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Nullable indicator combined with NOT NULL must fail */
    cols[1].null_offset = offsetof(SchemaUser, bio_is_null);
    cols[1].flags = CSQLITE_COL_NOT_NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));

    /* Nullable indicator combined with PRIMARY KEY on PK must fail */
    cols[0].null_offset = offsetof(SchemaUser, bio_is_null);
    cols[1].flags = 0U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&m));
}

static void test_overlapping_storage(csqlite_test_state *state)
{
    csqlite_column cols[] = { SchemaUser_columns[0], SchemaUser_columns[4],
                              SchemaUser_columns[6] };
    csqlite_model model = SchemaUser_model;
    model.columns = cols;
    model.column_count = 3;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_model_validate(&model));

    cols[1].offset = sizeof(int64_t) - 1U;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&model));
    cols[1] = SchemaUser_columns[4];
    cols[1].null_offset = cols[1].offset;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&model));
    cols[1].null_offset = cols[2].offset;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&model));
    cols[1].null_offset = cols[2].null_offset;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&model));
    cols[1].null_offset = CSQLITE_NO_OFFSET;
    cols[2].null_offset = cols[0].offset;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_model_validate(&model));
}

void register_schema_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "schema");
    TEST_RUN(state, test_schema_valid_declarative_models);
    TEST_RUN(state, test_schema_rejects_null_empty_and_invalid_names);
    TEST_RUN(state, test_schema_rejects_duplicate_columns_ci);
    TEST_RUN(state, test_schema_rejects_missing_or_multiple_pk_and_bad_autoinc);
    TEST_RUN(state, test_schema_rejects_invalid_offsets_sizes_and_flags);
    TEST_RUN(state, test_schema_rejects_invalid_fk_and_nullable_combos);
    TEST_RUN(state, test_overlapping_storage);
}
