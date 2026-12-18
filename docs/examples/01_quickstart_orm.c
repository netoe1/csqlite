/*
 * Showcase Example 01: Quickstart Mini-ORM (Target Complete API — Phases 0–4)
 *
 * Demonstrates zero-SQL database usage in C11:
 *   1. Define a plain C struct.
 *   2. Declare its schema mapping once with CSQLITE_MODEL().
 *   3. Connect implicitly with csqlite_connect() and auto-sync the schema.
 *   4. Perform Create / Read / Update / Delete directly on C structs.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "csqlite/csqlite.h"

typedef struct user {
    int64_t id;
    char name[64];
    char email[128];
    int age;
} User;

/* Declarative schema: maps struct fields via offsetof and generates DDL. */
CSQLITE_MODEL(User, "users",
    CSQLITE_PK(User, id),
    CSQLITE_TEXT(User, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(User, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(User, age, CSQLITE_NOT_NULL)
);

int main(void)
{
    csqlite_status st = CSQLITE_OK;

    /* 1. Connect to the default database (foreign keys enabled automatically). */
    st = csqlite_connect("app.db");
    if (st != CSQLITE_OK) {
        fprintf(stderr, "Connection failed: %s\n", csqlite_status_str(st));
        return 1;
    }

    /* 2. Automatically create the table if it does not exist yet. */
    st = csqlite_sync(&User_model);
    if (st != CSQLITE_OK) {
        fprintf(stderr, "Schema sync failed: %s (%s)\n",
                csqlite_status_str(st), csqlite_error());
        csqlite_disconnect();
        return 1;
    }

    /* 3. Create: inserts the struct and writes the generated ID into alice.id. */
    User alice = { .name = "Alice", .email = "alice@example.com", .age = 28 };
    st = csqlite_create(&User_model, &alice);
    if (st != CSQLITE_OK) {
        fprintf(stderr, "Create failed: %s (%s)\n",
                csqlite_status_str(st), csqlite_error());
        csqlite_disconnect();
        return 1;
    }
    printf("Created user id=%lld (%s)\n", (long long)alice.id, alice.name);

    /* 4. Read: fetch a row straight into a C struct by primary key. */
    User found = {0};
    bool exists = false;
    st = csqlite_find_by_id(&User_model, alice.id, &found, &exists);
    if (st == CSQLITE_OK && exists) {
        printf("Found: %s <%s>, age=%d\n", found.name, found.email, found.age);
    }

    /* 5. Update: modify the C struct and persist changes with zero SQL. */
    found.age = 29;
    st = csqlite_update(&User_model, &found);
    if (st == CSQLITE_OK) {
        printf("Updated %s to age=%d\n", found.name, found.age);
    }

    /* 6. Delete by primary key. */
    st = csqlite_delete_by_id(&User_model, found.id);
    if (st == CSQLITE_OK) {
        printf("Deleted user id=%lld\n", (long long)found.id);
    }

    /* 7. Cleanly disconnect the default session. */
    csqlite_disconnect();
    return 0;
}
