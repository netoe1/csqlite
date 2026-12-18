/*
 * Showcase Example 02: Fluent Query Builder (Target Complete API — Phases 0–4)
 *
 * Demonstrates composable, SQL-injection-proof queries with zero raw SQL:
 *   - Filtering with typed values (all bound via sqlite3_bind_*).
 *   - Sorting, pagination (LIMIT / OFFSET), and counting.
 *   - Joining related models safely.
 */

#include <stdint.h>
#include <stdio.h>

#include "csqlite/csqlite.h"

typedef struct user {
    int64_t id;
    char name[64];
    char email[128];
    int age;
} User;

typedef struct post {
    int64_t id;
    int64_t user_id;
    char title[128];
} Post;

CSQLITE_MODEL(User, "users",
    CSQLITE_PK(User, id),
    CSQLITE_TEXT(User, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(User, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(User, age, CSQLITE_NOT_NULL)
);

CSQLITE_MODEL(Post, "posts",
    CSQLITE_PK(Post, id),
    CSQLITE_FK(Post, user_id, User, id, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(Post, title, CSQLITE_NOT_NULL)
);

int main(void)
{
    if (csqlite_connect(":memory:") != CSQLITE_OK) {
        return 1;
    }

    csqlite_sync(&User_model);
    csqlite_sync(&Post_model);

    User alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    User bob   = { .name = "Bob",   .email = "bob@example.com",   .age = 17 };
    User carol = { .name = "Carol", .email = "carol@company.org", .age = 34 };
    csqlite_create(&User_model, &alice);
    csqlite_create(&User_model, &bob);
    csqlite_create(&User_model, &carol);

    Post welcome = { .user_id = alice.id, .title = "Hello csqlite" };
    csqlite_create(&Post_model, &welcome);

    /* 1. Filtered, sorted, paginated SELECT mapped directly to User structs. */
    User matches[16] = {0};
    size_t count = 0;

    csqlite_query *q = csqlite_from(&User_model);
    csqlite_where_gte(q, "age", csqlite_int(18));
    csqlite_and_where_like(q, "email", csqlite_text("%@example.com"));
    csqlite_order_by(q, "name", CSQLITE_ASC);
    csqlite_limit(q, 16);
    csqlite_offset(q, 0);

    if (csqlite_fetch_all(q, matches, 16, &count) == CSQLITE_OK) {
        printf("Adult @example.com users (%zu):\n", count);
        for (size_t i = 0; i < count; i++) {
            printf("  - %s (%d)\n", matches[i].name, matches[i].age);
        }
    }
    csqlite_query_free(q);

    /* 2. Count matching rows without loading structs into memory. */
    int64_t total_adults = 0;
    csqlite_query *cq = csqlite_from(&User_model);
    csqlite_where_gte(cq, "age", csqlite_int(18));
    if (csqlite_count(cq, &total_adults) == CSQLITE_OK) {
        printf("Total adult users: %lld\n", (long long)total_adults);
    }
    csqlite_query_free(cq);

    /* 3. Join posts with users using validated identifiers (no SQL strings). */
    Post alice_posts[16] = {0};
    size_t post_count = 0;

    csqlite_query *jq = csqlite_from(&Post_model);
    csqlite_join(jq, &User_model, "posts.user_id", "users.id");
    csqlite_where_eq(jq, "users.email", csqlite_text("alice@example.com"));
    if (csqlite_fetch_all(jq, alice_posts, 16, &post_count) == CSQLITE_OK) {
        printf("Posts by Alice: %zu\n", post_count);
    }
    csqlite_query_free(jq);

    csqlite_disconnect();
    return 0;
}
