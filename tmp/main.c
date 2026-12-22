#include <stdint.h>
#include <stdio.h>
#include "csqlite/csqlite.h"

typedef struct user {
    int64_t id;
    char name[64];
    char email[128];
    int32_t age;
} User;

CSQLITE_MODEL(User, "users",
    CSQLITE_PK(User, id),
    CSQLITE_TEXT(User, name, CSQLITE_NOT_NULL),
    CSQLITE_TEXT(User, email, CSQLITE_NOT_NULL | CSQLITE_UNIQUE),
    CSQLITE_INT(User, age, CSQLITE_NOT_NULL)
);

int main(void) {
    csqlite_status st = csqlite_connect("tmp/test.db");
    if (st != CSQLITE_OK) {
        printf("Erro ao conectar: %s\n", csqlite_status_str(st));
        return 1;
    }

    /* Opcional: ver exatamente o DDL que o csqlite gera */
    char ddl[512];
    if (csqlite_schema_create_sql(&User_model, ddl, sizeof(ddl)) == CSQLITE_OK) {
        printf("DDL gerado: %s\n", ddl);
    }

    /* Cria a tabela se ainda não existir (seguro chamar sempre) */
    st = csqlite_sync(&User_model);
    if (st != CSQLITE_OK) {
        printf("Erro no sync: %s (%s)\n", csqlite_status_str(st), csqlite_error());
        csqlite_disconnect();
        return 1;
    }

    puts("Tabela 'users' sincronizada com sucesso!");
    csqlite_disconnect();
    return 0;
}