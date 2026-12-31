#include <math.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "csqlite/csqlite.h"
#include "test_harness.h"

/* --- Models covering auto-PK, FKs, all column types, manual PK, and nullable --- */

typedef struct orm_user {
    int64_t id;
    char name[64];
    char email[128];
    int32_t age;
} OrmUser;

CSQLITE_MODEL(OrmUser, "users",
    CSQLITE_PK(OrmUser, id),
    CSQLITE_TEXT(OrmUser, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(OrmUser, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(OrmUser, age, CSQLITE_NOT_NULL)
);

typedef struct orm_post {
    int64_t id;
    int64_t user_id;
    char title[64];
} OrmPost;

CSQLITE_MODEL(OrmPost, "posts",
    CSQLITE_PK(OrmPost, id),
    CSQLITE_FK(OrmPost, user_id, OrmUser, id, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(OrmPost, title, CSQLITE_NOT_NULL)
);

typedef struct orm_solo {
    int64_t id;
} OrmSolo;

CSQLITE_MODEL(OrmSolo, "solos",
    CSQLITE_PK(OrmSolo, id)
);

typedef struct orm_all_types {
    int32_t id;
    int64_t big_num;
    float ratio;
    double score;
    char label[16];
    unsigned char digest[4];
    char note[16];
    bool note_is_null;
    char tag[16]; /* Nullable without explicit bool indicator */
} OrmAllTypes;

CSQLITE_MODEL(OrmAllTypes, "all_types",
    CSQLITE_INT(OrmAllTypes, id, CSQLITE_PRIMARY_KEY),
    CSQLITE_INT(OrmAllTypes, big_num, CSQLITE_NOT_NULL),
    CSQLITE_REAL(OrmAllTypes, ratio, CSQLITE_NOT_NULL),
    CSQLITE_REAL(OrmAllTypes, score, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(OrmAllTypes, label, CSQLITE_NOT_NULL),
    CSQLITE_BLOB(OrmAllTypes, digest, CSQLITE_NOT_NULL),
    CSQLITE_NULLABLE(OrmAllTypes, note, note_is_null, CSQLITE_COL_TEXT, 0),
    CSQLITE_TEXT(OrmAllTypes, tag, 0)
);

typedef struct orm_text_pk {
    char code[16];
    int32_t qty;
} OrmTextPk;

CSQLITE_MODEL(OrmTextPk, "text_pks",
    CSQLITE_TEXT(OrmTextPk, code, CSQLITE_PRIMARY_KEY),
    CSQLITE_INT(OrmTextPk, qty, CSQLITE_NOT_NULL)
);

typedef struct orm_tiny_blob {
    int64_t id;
    unsigned char data[2];
} OrmTinyBlob;

CSQLITE_MODEL(OrmTinyBlob, "tiny_blobs",
    CSQLITE_PK(OrmTinyBlob, id),
    CSQLITE_BLOB(OrmTinyBlob, data, CSQLITE_NOT_NULL)
);

typedef struct orm_account {
    int64_t id;
    char owner[32];
    int64_t balance;
} OrmAccount;

CSQLITE_MODEL(OrmAccount, "accounts",
    CSQLITE_PK(OrmAccount, id),
    CSQLITE_TEXT(OrmAccount, owner, CSQLITE_NOT_NULL),
    CSQLITE_INT(OrmAccount, balance, CSQLITE_NOT_NULL)
);

typedef struct transfer_ctx {
    int64_t from_id;
    int64_t to_id;
    int64_t amount;
} TransferCtx;

static csqlite_status transfer_accounts(csqlite_conn *conn, void *raw_ctx)
{
    TransferCtx *ctx = (TransferCtx *)raw_ctx;
    OrmAccount sender = {0};
    OrmAccount receiver = {0};
    bool found = false;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_find_by_id_on(conn, &OrmAccount_model, ctx->from_id,
                               &sender, &found);
    if (st != CSQLITE_OK || !found) {
        return st != CSQLITE_OK ? st : CSQLITE_ERR_NOT_FOUND;
    }

    st = csqlite_find_by_id_on(conn, &OrmAccount_model, ctx->to_id,
                               &receiver, &found);
    if (st != CSQLITE_OK || !found) {
        return st != CSQLITE_OK ? st : CSQLITE_ERR_NOT_FOUND;
    }

    /* Update receiver first so failing balance check proves rollback. */
    receiver.balance += ctx->amount;
    st = csqlite_update_on(conn, &OrmAccount_model, &receiver);
    if (st != CSQLITE_OK) {
        return st;
    }

    if (sender.balance < ctx->amount) {
        return CSQLITE_ERR_RANGE;
    }

    sender.balance -= ctx->amount;
    return csqlite_update_on(conn, &OrmAccount_model, &sender);
}

static void test_orm_crud_lifecycle_default_conn(csqlite_test_state *state)
{
    OrmUser alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    OrmUser bob = { .name = "Bob", .email = "bob@example.com", .age = 31 };
    OrmUser found = {0};
    OrmUser all[8];
    OrmSolo solo = {0};
    OrmSolo solo_found = {0};
    bool exists = false;
    size_t count = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmSolo_model));

    /* Create populates generated AUTOINCREMENT PKs. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &alice));
    TEST_ASSERT_EQ_INT(state, 1, alice.id);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &bob));
    TEST_ASSERT_EQ_INT(state, 2, bob.id);

    /* Single-column AUTOINCREMENT model inserts NULL and receives generated ID. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmSolo_model, &solo));
    TEST_ASSERT_EQ_INT(state, 1, solo.id);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmSolo_model, solo.id,
                                          &solo_found, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 1, solo_found.id);

    /* Read back full user struct. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmUser_model, alice.id,
                                          &found, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, alice.id, found.id);
    TEST_ASSERT_EQ_STR(state, "Alice", found.name);
    TEST_ASSERT_EQ_STR(state, "alice@example.com", found.email);
    TEST_ASSERT_EQ_INT(state, 28, found.age);

    /* Update persists changes. */
    found.age = 29;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_update(&OrmUser_model, &found));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmUser_model, alice.id,
                                          &found, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 29, found.age);

    /* find_all returns rows ordered by PK ascending. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_all(&OrmUser_model, all, 8, &count));
    TEST_ASSERT_EQ_INT(state, 2, count);
    TEST_ASSERT_EQ_INT(state, 1, all[0].id);
    TEST_ASSERT_EQ_STR(state, "Alice", all[0].name);
    TEST_ASSERT_EQ_INT(state, 2, all[1].id);
    TEST_ASSERT_EQ_STR(state, "Bob", all[1].name);

    /* Delete removes matching row. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_delete_by_id(&OrmUser_model, alice.id));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmUser_model, alice.id,
                                          &found, &exists));
    TEST_ASSERT(state, !exists);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_all(&OrmUser_model, all, 8, &count));
    TEST_ASSERT_EQ_INT(state, 1, count);
    TEST_ASSERT_EQ_INT(state, 2, all[0].id);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_orm_types_manual_pk_and_nullable(csqlite_test_state *state)
{
    OrmAllTypes item = {0};
    OrmAllTypes loaded = {0};
    csqlite_query *q = NULL;
    bool exists = false;
    const unsigned char expected_digest[4] = { 0xDE, 0xAD, 0xBE, 0xEF };

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmAllTypes_model));

    /* Manual non-AUTOINCREMENT int32_t PK, NULL note, empty tag */
    item.id = 42;
    item.big_num = 9000000000LL;
    item.ratio = 1.5f;
    item.score = 42.25;
    memcpy(item.label, "alpha", 6);
    memcpy(item.digest, expected_digest, sizeof(expected_digest));
    item.note_is_null = true;
    memcpy(item.note, "ignored", 8);
    memcpy(item.tag, "v1", 3);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmAllTypes_model, &item));
    TEST_ASSERT_EQ_INT(state, 42, item.id); /* Manual PK preserved */

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAllTypes_model, 42, &loaded, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 42, loaded.id);
    TEST_ASSERT_EQ_INT(state, 9000000000LL, loaded.big_num);
    TEST_ASSERT(state, loaded.ratio == 1.5f);
    TEST_ASSERT(state, loaded.score == 42.25);
    TEST_ASSERT_EQ_STR(state, "alpha", loaded.label);
    TEST_ASSERT(state, memcmp(loaded.digest, expected_digest, 4) == 0);
    TEST_ASSERT(state, loaded.note_is_null);
    TEST_ASSERT_EQ_STR(state, "", loaded.note);
    TEST_ASSERT_EQ_STR(state, "v1", loaded.tag);

    /* Update nullable field: NULL -> non-NULL */
    loaded.note_is_null = false;
    memcpy(loaded.note, "hello", 6);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_update(&OrmAllTypes_model, &loaded));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAllTypes_model, 42, &loaded, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT(state, !loaded.note_is_null);
    TEST_ASSERT_EQ_STR(state, "hello", loaded.note);

    /* Update nullable field: non-NULL -> NULL */
    loaded.note_is_null = true;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_update(&OrmAllTypes_model, &loaded));

    /* Set nullable column WITHOUT null_offset to SQL NULL via Query Builder. */
    q = csqlite_query_update("all_types");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "tag", csqlite_null()));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "id", csqlite_int(42)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAllTypes_model, 42, &loaded, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT(state, loaded.note_is_null);
    TEST_ASSERT_EQ_STR(state, "", loaded.note);
    TEST_ASSERT_EQ_STR(state, "", loaded.tag);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_orm_from_query_builder_and_joins(csqlite_test_state *state)
{
    OrmUser alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    OrmUser bob = { .name = "Bob", .email = "bob@example.com", .age = 17 };
    OrmUser carol = { .name = "Carol", .email = "carol@example.com", .age = 34 };
    OrmPost p1 = {0};
    OrmPost p2 = {0};
    OrmUser users[4];
    OrmPost posts[4];
    csqlite_query *q = NULL;
    int64_t total = 0;
    size_t count = 0;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmPost_model));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &alice));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &bob));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &carol));

    p1.user_id = alice.id;
    memcpy(p1.title, "First Post", 11);
    p2.user_id = alice.id;
    memcpy(p2.title, "Second Post", 12);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmPost_model, &p1));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmPost_model, &p2));

    /* Filtered, sorted, paginated SELECT via csqlite_from */
    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_gte(q, "age", csqlite_int(18)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_and_where_like(q, "email", csqlite_text("%@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "name", CSQLITE_DESC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_limit(q, 2));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_offset(q, 0));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count(q, &total));
    TEST_ASSERT_EQ_INT(state, 2, total);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all(q, users, 4, &count));
    TEST_ASSERT_EQ_INT(state, 2, count);
    TEST_ASSERT_EQ_STR(state, "Carol", users[0].name);
    TEST_ASSERT_EQ_STR(state, "Alice", users[1].name);

    /* max_items caps cleanly without error even when more rows match. */
    count = 99;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all(q, users, 1, &count));
    TEST_ASSERT_EQ_INT(state, 1, count);
    TEST_ASSERT_EQ_STR(state, "Carol", users[0].name);

    /* max_items == 0 allows NULL out_array and returns CSQLITE_OK with count 0. */
    count = 99;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all(q, NULL, 0, &count));
    TEST_ASSERT_EQ_INT(state, 0, count);
    csqlite_query_free(q);

    /* INNER JOIN using model descriptors */
    q = csqlite_from(&OrmPost_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_join(q, &OrmUser_model, "posts.user_id", "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "users.email", csqlite_text("alice@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "posts.id", CSQLITE_ASC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all(q, posts, 4, &count));
    TEST_ASSERT_EQ_INT(state, 2, count);
    TEST_ASSERT_EQ_STR(state, "First Post", posts[0].title);
    TEST_ASSERT_EQ_STR(state, "Second Post", posts[1].title);
    csqlite_query_free(q);

    /* LEFT JOIN keeps users even without posts */
    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_left_join(q, &OrmPost_model, "users.id", "posts.user_id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_is_null(q, "posts.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_order_by(q, "users.id", CSQLITE_ASC));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all(q, users, 4, &count));
    TEST_ASSERT_EQ_INT(state, 2, count);
    TEST_ASSERT_EQ_STR(state, "Bob", users[0].name);
    TEST_ASSERT_EQ_STR(state, "Carol", users[1].name);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_orm_transactions_and_multi_db(csqlite_test_state *state)
{
    OrmAccount alice = { .owner = "Alice", .balance = 100 };
    OrmAccount bob = { .owner = "Bob", .balance = 50 };
    OrmAccount check = {0};
    TransferCtx ok_tx;
    TransferCtx bad_tx;
    csqlite_conn *other = NULL;
    OrmUser other_user = { .name = "Eve", .email = "eve@other.org", .age = 22 };
    OrmUser other_found = {0};
    bool exists = false;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmAccount_model));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmAccount_model, &alice));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmAccount_model, &bob));

    /* Successful callback transaction commits automatically. */
    ok_tx.from_id = alice.id;
    ok_tx.to_id = bob.id;
    ok_tx.amount = 30;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_transaction(transfer_accounts, &ok_tx));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAccount_model, alice.id, &check, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 70, check.balance);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAccount_model, bob.id, &check, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 80, check.balance);

    /* Failing callback transaction rolls back receiver's partial credit. */
    bad_tx.from_id = alice.id;
    bad_tx.to_id = bob.id;
    bad_tx.amount = 500;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_transaction(transfer_accounts, &bad_tx));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAccount_model, alice.id, &check, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 70, check.balance);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmAccount_model, bob.id, &check, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_INT(state, 80, check.balance);

    /* Secondary explicit connection runs isolated _on CRUD operations. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &other));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(other, &OrmUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_create_on(other, &OrmUser_model, &other_user));
    TEST_ASSERT_EQ_INT(state, 1, other_user.id);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id_on(other, &OrmUser_model, other_user.id,
                                             &other_found, &exists));
    TEST_ASSERT(state, exists);
    TEST_ASSERT_EQ_STR(state, "Eve", other_found.name);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_delete_by_id_on(other, &OrmUser_model, other_user.id));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(other));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_orm_missing_records_and_constraints(csqlite_test_state *state)
{
    OrmUser alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    OrmUser dup = { .id = 999, .name = "Dup", .email = "alice@example.com", .age = 40 };
    OrmUser ghost = { .id = 777, .name = "Ghost", .email = "g@example.com", .age = 10 };
    OrmUser found;
    OrmPost orphan = { .user_id = 9999, .title = "Orphan" };
    csqlite_query *q = NULL;
    bool exists = true;

    memset(&found, 0xAB, sizeof(found));

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmUser_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmPost_model));

    /* Missing ID returns CSQLITE_OK, *out_found == false, zeroed out_entity. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_find_by_id(&OrmUser_model, 1234, &found, &exists));
    TEST_ASSERT(state, !exists);
    TEST_ASSERT_EQ_INT(state, 0, found.id);
    TEST_ASSERT_EQ_INT(state, 0, found.age);

    /* update / delete miss returns CSQLITE_ERR_NOT_FOUND. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_NOT_FOUND,
                       csqlite_update(&OrmUser_model, &ghost));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_NOT_FOUND,
                       csqlite_delete_by_id(&OrmUser_model, 777));

    /* UNIQUE violation leaves caller's PK untouched. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmUser_model, &alice));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT,
                       csqlite_create(&OrmUser_model, &dup));
    TEST_ASSERT_EQ_INT(state, 999, dup.id);

    /* FOREIGN KEY violation returns CSQLITE_ERR_CONSTRAINT. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT,
                       csqlite_create(&OrmPost_model, &orphan));

    /* NOT NULL constraint violation via Query Builder returns CSQLITE_ERR_CONSTRAINT. */
    q = csqlite_query_insert("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "name", csqlite_null()));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "email", csqlite_text("n@example.com")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "age", csqlite_int(20)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_query_exec(q));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_orm_range_bounds_and_error_paths(csqlite_test_state *state)
{
    csqlite_model invalid_model = {0};
    OrmAllTypes row = {0};
    OrmTextPk item = { .code = "SKU-1", .qty = 5 };
    OrmTextPk loaded_item = {0};
    OrmTextPk items[2];
    OrmSolo solo = { .id = 1 };
    OrmTinyBlob tb = {0};
    OrmUser user = {0};
    csqlite_query *q = NULL;
    bool exists = false;
    size_t count = 0;

    /* Disconnected calls: invalid args return INVALID_ARG; valid args return STATE. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_create(&invalid_model, &user));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_create(&OrmUser_model, &user));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_find_by_id(&OrmUser_model, 1, &user, &exists));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_find_all(&OrmUser_model, &user, 1, &count));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_update(&OrmUser_model, &user));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_delete_by_id(&OrmUser_model, 1));
    TEST_ASSERT(state, csqlite_from(&invalid_model) == NULL);

    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_fetch_all(q, &user, 1, &count));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_fetch_all(q, NULL, 1, &count));
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_connect(":memory:"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmAllTypes_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmTextPk_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmTinyBlob_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync(&OrmUser_model));

    /* Raw csqlite_query_select rejected by csqlite_fetch_all with CSQLITE_ERR_STATE. */
    q = csqlite_query_select("users");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_fetch_all(q, &user, 1, &count));
    csqlite_query_free(q);

    /* Extra projected column causes column-count mismatch -> CSQLITE_ERR_STATE. */
    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_column(q, "users.id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_create(&OrmUser_model,
                                      &(OrmUser){ .name = "A", .email = "a@x.com", .age = 1 }));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_STATE,
                       csqlite_fetch_all(q, &user, 1, &count));
    csqlite_query_free(q);

    /* Invalid target_model latches CSQLITE_ERR_INVALID_ARG on csqlite_join/left_join. */
    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_join(q, &invalid_model, "users.id", "posts.user_id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_status(q));
    csqlite_query_free(q);

    q = csqlite_from(&OrmUser_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_left_join(q, &invalid_model, "users.id", "posts.user_id"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG, csqlite_query_status(q));
    csqlite_query_free(q);

    /* Single-column update rejected. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_update(&OrmSolo_model, &solo));

    /* int32_t PK range checks on find_by_id and delete_by_id. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_find_by_id(&OrmAllTypes_model,
                                          (int64_t)INT32_MAX + 1LL,
                                          &row, &exists));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_delete_by_id(&OrmAllTypes_model,
                                            (int64_t)INT32_MIN - 1LL));

    /* SQLite value overflowing int32_t struct field -> CSQLITE_ERR_RANGE. */
    q = csqlite_query_insert("all_types");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "id", csqlite_int((int64_t)INT32_MAX + 5LL)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "big_num", csqlite_int(1)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "ratio", csqlite_real(1.0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "score", csqlite_real(1.0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "label", csqlite_text("ok")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "digest", csqlite_blob("abcd", 4)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    csqlite_query_free(q);

    q = csqlite_from(&OrmAllTypes_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_fetch_all(q, &row, 1, &count));
    TEST_ASSERT_EQ_INT(state, 0, count);
    csqlite_query_free(q);

    /* TEXT overflow -> CSQLITE_ERR_RANGE; unterminated TEXT -> CSQLITE_ERR_INVALID_ARG. */
    q = csqlite_query_insert("all_types");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "id", csqlite_int(7)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "big_num", csqlite_int(1)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "ratio", csqlite_real(1.0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_set(q, "score", csqlite_real(1.0)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "label", csqlite_text("0123456789abcdef")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "digest", csqlite_blob("abcd", 4)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_find_by_id(&OrmAllTypes_model, 7, &row, &exists));

    memset(&row, 0, sizeof(row));
    row.id = 8;
    memset(row.label, 'x', sizeof(row.label)); /* Missing NUL terminator */
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_create(&OrmAllTypes_model, &row));

    /* BLOB overflow -> CSQLITE_ERR_RANGE. */
    q = csqlite_query_insert("tiny_blobs");
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_query_set(q, "data", csqlite_blob("1234", 4)));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_query_exec(q));
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                       csqlite_find_by_id(&OrmTinyBlob_model, 1, &tb, &exists));

    /* TEXT PK works with create/update/from+fetch_all, rejected by *_by_id. */
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create(&OrmTextPk_model, &item));
    item.qty = 12;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_update(&OrmTextPk_model, &item));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_find_by_id(&OrmTextPk_model, 1, &loaded_item, &exists));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_delete_by_id(&OrmTextPk_model, 1));

    q = csqlite_from(&OrmTextPk_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_where_eq(q, "code", csqlite_text("SKU-1")));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK,
                       csqlite_fetch_all(q, items, 2, &count));
    TEST_ASSERT_EQ_INT(state, 1, count);
    TEST_ASSERT_EQ_STR(state, "SKU-1", items[0].code);
    TEST_ASSERT_EQ_INT(state, 12, items[0].qty);
    csqlite_query_free(q);

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_disconnect());
}

static void test_invalid_model_preserves_output(csqlite_test_state *state)
{
    csqlite_model invalid = OrmUser_model;
    OrmUser user = { .id = 42 };
    bool found = true;
    csqlite_conn *conn = NULL;
    invalid.columns = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_find_by_id_on(conn, &invalid, 1, &user, &found));
    TEST_ASSERT(state, !found && user.id == 42);
    found = true;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_INVALID_ARG,
                       csqlite_find_by_id(&invalid, 1, &user, &found));
    TEST_ASSERT(state, !found && user.id == 42);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_unrepresentable_values(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    OrmAllTypes item = {0};
    bool found = false;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmAllTypes_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "INSERT INTO all_types(id,big_num,ratio,score,label,digest) VALUES"
        "(1,0,1,0,'a'||char(0)||'b',X'01'),"
        "(2,0,1e100,0,'ok',X'01'),(3,0,-1e100,0,'ok',X'01')"));
    for (int id = 1; id <= 3; ++id) {
        TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE,
                           csqlite_find_by_id_on(conn, &OrmAllTypes_model, id, &item, &found));
        TEST_ASSERT(state, !found && item.id == 0);
    }
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}


static void test_ignored_insert_preserves_id(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    OrmSolo a = {0}, b = {.id = 99};
    OrmTextPk text = {.code = "ignored", .qty = 1};

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmSolo_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create_on(conn, &OrmSolo_model, &a));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "CREATE TRIGGER ignore_insert BEFORE INSERT ON solos BEGIN SELECT RAISE(IGNORE); END"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_NOT_FOUND, csqlite_create_on(conn, &OrmSolo_model, &b));
    TEST_ASSERT_EQ_INT(state, 99, b.id);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmTextPk_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "CREATE TRIGGER ignore_text BEFORE INSERT ON text_pks BEGIN SELECT RAISE(IGNORE); END"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_NOT_FOUND, csqlite_create_on(conn, &OrmTextPk_model, &text));
    TEST_ASSERT_EQ_STR(state, "ignored", text.code);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_fetch_stops_at_capacity(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    OrmSolo row = {0};
    size_t count = 0;
    csqlite_query *q = NULL;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "CREATE VIEW solos AS SELECT 1 AS id UNION ALL SELECT abs(-9223372036854775808)"));
    q = csqlite_from(&OrmSolo_model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_fetch_all_on(conn, q, &row, 1, &count));
    TEST_ASSERT_EQ_INT(state, 1, count);
    TEST_ASSERT_EQ_INT(state, 1, row.id);
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_strict_storage_classes(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    OrmAllTypes item = {0};
    bool found = false;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmAllTypes_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn,
        "INSERT INTO all_types(id,big_num,ratio,score,label,digest) VALUES"
        "(1,'abc',1,0,'ok',X'01'),(2,3.75,1,0,'ok',X'01'),"
        "(3,1,'abc',0,'ok',X'01'),(4,1,1,0,X'01',X'01'),(5,1,1,0,'ok','abc')"));
    for (int id = 1; id <= 5; ++id) {
        TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_SQL,
                           csqlite_find_by_id_on(conn, &OrmAllTypes_model, id, &item, &found));
        TEST_ASSERT(state, !found);
        TEST_ASSERT_EQ_INT(state, 0, item.id);
    }
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_reject_nan_entity(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    OrmAllTypes item = {.id = 6, .ratio = NAN};
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmAllTypes_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_create_on(conn, &OrmAllTypes_model, &item));
    item.ratio = 1.0f;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_create_on(conn, &OrmAllTypes_model, &item));
    item.score = NAN;
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_RANGE, csqlite_update_on(conn, &OrmAllTypes_model, &item));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

static void test_non_integer_pk_rejects_null(csqlite_test_state *state)
{
    csqlite_conn *conn = NULL;
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, &OrmTextPk_model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_ERR_CONSTRAINT, csqlite_exec(conn, "INSERT INTO text_pks(code,qty) VALUES(NULL,1)"));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
}

typedef struct { unsigned char k[2]; int64_t marker; } BlobRow;
typedef struct { float k; int64_t marker; } FloatRow;
typedef struct { double k; int64_t marker; } DoubleRow;

CSQLITE_MODEL(BlobRow, "records",
    CSQLITE_BLOB(BlobRow, k, CSQLITE_PRIMARY_KEY),
    CSQLITE_INT(BlobRow, marker, CSQLITE_NOT_NULL));
CSQLITE_MODEL(FloatRow, "records",
    CSQLITE_REAL(FloatRow, k, CSQLITE_PRIMARY_KEY),
    CSQLITE_INT(FloatRow, marker, CSQLITE_NOT_NULL));
CSQLITE_MODEL(DoubleRow, "records",
    CSQLITE_REAL(DoubleRow, k, CSQLITE_PRIMARY_KEY),
    CSQLITE_INT(DoubleRow, marker, CSQLITE_NOT_NULL));

/* A mapped key must still identify exactly the row selected by marker. */
static void check_key_roundtrip(csqlite_test_state *state, const csqlite_model *model,
                                void *row, int64_t *marker, const char *seed, bool exact)
{
    csqlite_conn *conn = NULL;
    csqlite_query *q = NULL;
    size_t count = 1;
    int64_t remaining = -1;
    int64_t untouched = -1;

    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_open(":memory:", &conn));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_sync_on(conn, model));
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_exec(conn, seed));
    q = csqlite_from(model);
    TEST_ASSERT(state, q != NULL);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_eq(q, "marker", csqlite_int(10)));
    csqlite_status st = csqlite_fetch_all_on(conn, q, row, 1, &count);
    if (exact && st == CSQLITE_OK && count == 1 && *marker == 10) {
        *marker = 30;
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_update_on(conn, model, row));
        TEST_ASSERT_EQ_INT(state, 1, csqlite_changes(conn));
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &remaining));
        csqlite_query_free(q);
        q = csqlite_from(model);
        TEST_ASSERT(state, q != NULL);
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_where_eq(q, "marker", csqlite_int(20)));
        TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_count_on(conn, q, &untouched));
    }
    csqlite_query_free(q);
    TEST_ASSERT_EQ_INT(state, CSQLITE_OK, csqlite_close(conn));
    TEST_ASSERT_EQ_INT(state, exact ? CSQLITE_OK : CSQLITE_ERR_RANGE, st);
    TEST_ASSERT_EQ_INT(state, exact ? 1 : 0, count);
    if (exact) {
        TEST_ASSERT_EQ_INT(state, 0, remaining);
        TEST_ASSERT_EQ_INT(state, 1, untouched);
    }
}

static void test_key_full_blob(csqlite_test_state *state)
{
    BlobRow row = {0};
    check_key_roundtrip(state, &BlobRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(X'0102',10),(X'0100',20)", true);
}

static void test_key_short_blob(csqlite_test_state *state)
{
    BlobRow row = {0};
    check_key_roundtrip(state, &BlobRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(X'01',10),(X'0100',20)", false);
}

static void test_key_empty_blob(csqlite_test_state *state)
{
    BlobRow row = {0};
    check_key_roundtrip(state, &BlobRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(X'',10),(X'0000',20)", false);
}

static void test_key_exact_float(csqlite_test_state *state)
{
    FloatRow row = {0};
    check_key_roundtrip(state, &FloatRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(1.5,10),(1.0,20)", true);
}

static void test_key_rounded_float(csqlite_test_state *state)
{
    FloatRow row = {0};
    check_key_roundtrip(state, &FloatRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(1.00000001,10),(1.0,20)", false);
}

static void test_key_double(csqlite_test_state *state)
{
    DoubleRow row = {0};
    check_key_roundtrip(state, &DoubleRow_model, &row, &row.marker,
                        "INSERT INTO records VALUES(1.00000001,10),(1.0,20)", true);
}

void register_orm_tests(csqlite_test_state *state)
{
    TEST_SUITE_BEGIN(state, "orm");
    TEST_RUN(state, test_key_full_blob);
    TEST_RUN(state, test_key_short_blob);
    TEST_RUN(state, test_key_empty_blob);
    TEST_RUN(state, test_key_exact_float);
    TEST_RUN(state, test_key_rounded_float);
    TEST_RUN(state, test_key_double);
    TEST_RUN(state, test_ignored_insert_preserves_id);
    TEST_RUN(state, test_fetch_stops_at_capacity);
    TEST_RUN(state, test_strict_storage_classes);
    TEST_RUN(state, test_reject_nan_entity);
    TEST_RUN(state, test_non_integer_pk_rejects_null);
    TEST_RUN(state, test_orm_crud_lifecycle_default_conn);
    TEST_RUN(state, test_orm_types_manual_pk_and_nullable);
    TEST_RUN(state, test_orm_from_query_builder_and_joins);
    TEST_RUN(state, test_orm_transactions_and_multi_db);
    TEST_RUN(state, test_orm_missing_records_and_constraints);
    TEST_RUN(state, test_orm_range_bounds_and_error_paths);
    TEST_RUN(state, test_invalid_model_preserves_output);
    TEST_RUN(state, test_unrepresentable_values);
}
