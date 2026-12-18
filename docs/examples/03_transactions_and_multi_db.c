/*
 * Showcase Example 03: Automatic Transactions & Multi-Database Handles
 * (Target Complete API — Phases 0–4)
 *
 * Demonstrates:
 *   1. Automatic callback transactions via csqlite_transaction():
 *      - Returns CSQLITE_OK  -> commits automatically.
 *      - Returns any error   -> rolls back automatically.
 *   2. Explicit connection handles via csqlite_open() + `_on()` variants
 *      when an application needs more than one database open simultaneously.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "csqlite/csqlite.h"

typedef struct account {
    int64_t id;
    char owner[64];
    int64_t balance;
} Account;

typedef struct audit_event {
    int64_t id;
    char action[64];
    int64_t amount;
} AuditEvent;

CSQLITE_MODEL(Account, "accounts",
    CSQLITE_PK(Account, id),
    CSQLITE_TEXT(Account, owner, CSQLITE_NOT_NULL),
    CSQLITE_INT(Account, balance, CSQLITE_NOT_NULL)
);

CSQLITE_MODEL(AuditEvent, "audit_events",
    CSQLITE_PK(AuditEvent, id),
    CSQLITE_TEXT(AuditEvent, action, CSQLITE_NOT_NULL),
    CSQLITE_INT(AuditEvent, amount, CSQLITE_NOT_NULL)
);

typedef struct transfer_ctx {
    int64_t from_id;
    int64_t to_id;
    int64_t amount;
} TransferCtx;

/*
 * Transaction callback: csqlite_transaction() begins before calling this
 * function, commits if it returns CSQLITE_OK, and rolls back on any error.
 */
static csqlite_status transfer_funds(csqlite_conn *conn, void *raw_ctx)
{
    TransferCtx *ctx = (TransferCtx *)raw_ctx;
    Account sender = {0};
    Account receiver = {0};
    bool found = false;
    csqlite_status st = CSQLITE_OK;

    st = csqlite_find_by_id_on(conn, &Account_model, ctx->from_id, &sender, &found);
    if (st != CSQLITE_OK || !found) {
        return st != CSQLITE_OK ? st : CSQLITE_ERR_NOT_FOUND;
    }

    st = csqlite_find_by_id_on(conn, &Account_model, ctx->to_id, &receiver, &found);
    if (st != CSQLITE_OK || !found) {
        return st != CSQLITE_OK ? st : CSQLITE_ERR_NOT_FOUND;
    }

    /* Update receiver first, then validate sender balance to prove rollback. */
    receiver.balance += ctx->amount;
    st = csqlite_update_on(conn, &Account_model, &receiver);
    if (st != CSQLITE_OK) {
        return st;
    }

    if (sender.balance < ctx->amount) {
        /* Returning an error triggers an automatic ROLLBACK of receiver. */
        return CSQLITE_ERR_RANGE;
    }

    sender.balance -= ctx->amount;
    return csqlite_update_on(conn, &Account_model, &sender);
}

static csqlite_status record_audit_batch(csqlite_conn *analytics, void *raw_ctx)
{
    const TransferCtx *ctx = (const TransferCtx *)raw_ctx;
    AuditEvent ev = { .action = "transfer_ok", .amount = ctx->amount };
    return csqlite_create_on(analytics, &AuditEvent_model, &ev);
}

int main(void)
{
    /* 1. Default connection for main application data. */
    if (csqlite_connect("ledger.db") != CSQLITE_OK) {
        return 1;
    }
    csqlite_sync(&Account_model);

    Account alice = { .owner = "Alice", .balance = 100 };
    Account bob   = { .owner = "Bob",   .balance = 50 };
    csqlite_create(&Account_model, &alice);
    csqlite_create(&Account_model, &bob);

    /* Successful transfer -> auto-commits (Alice=70, Bob=80). */
    TransferCtx ok_tx = { .from_id = alice.id, .to_id = bob.id, .amount = 30 };
    if (csqlite_transaction(transfer_funds, &ok_tx) == CSQLITE_OK) {
        printf("Transfer of 30 committed automatically.\n");
    }

    /* Failing transfer -> auto-rolls back Bob's partial credit. */
    TransferCtx bad_tx = { .from_id = alice.id, .to_id = bob.id, .amount = 500 };
    if (csqlite_transaction(transfer_funds, &bad_tx) == CSQLITE_ERR_RANGE) {
        printf("Insufficient funds: transaction rolled back automatically.\n");
    }

    /* 2. Secondary explicit handle for an independent analytics database. */
    csqlite_conn *analytics = NULL;
    if (csqlite_open("analytics.db", &analytics) == CSQLITE_OK) {
        csqlite_sync_on(analytics, &AuditEvent_model);
        csqlite_transaction_on(analytics, record_audit_batch, &ok_tx);
        csqlite_close(analytics);
    }

    csqlite_disconnect();
    return 0;
}
