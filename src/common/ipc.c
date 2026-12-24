#include "ipc.h"
#include <stdio.h>
#include <string.h>
#include <sys/shm.h>

key_t ipc_klucz(const char *sciezka, int proj) {
    key_t k = ftok(sciezka, proj);
    if (k == -1) perror("ftok");
    return k;
}

shm_t *shm_utworz(key_t klucz) {
    // IPC_EXCL - blad, jak taka pamiec juz jest (nie chcemy cudzych smieci)
    int id = shmget(klucz, sizeof(shm_t), IPC_CREAT | IPC_EXCL | 0600);
    if (id == -1) {
        perror("shmget");
        return NULL;
    }

    shm_t *p = shmat(id, NULL, 0);
    if (p == (void *)-1) {
        perror("shmat");
        shmctl(id, IPC_RMID, NULL);   // nie zostawiam smieci
        return NULL;
    }

    memset(p, 0, sizeof *p);
    return p;
}

shm_t *shm_dolacz(key_t klucz) {
    int id = shmget(klucz, 0, 0600);
    if (id == -1) {
        perror("shmget (dolacz)");
        return NULL;
    }

    shm_t *p = shmat(id, NULL, 0);
    if (p == (void *)-1) {
        perror("shmat (dolacz)");
        return NULL;
    }
    return p;
}

int shm_odlacz(shm_t *p) {
    if (shmdt(p) == -1) {
        perror("shmdt");
        return -1;
    }
    return 0;
}

int shm_usun(key_t klucz) {
    int id = shmget(klucz, 0, 0600);
    if (id == -1) {
        perror("shmget (usun)");
        return -1;
    }
    if (shmctl(id, IPC_RMID, NULL) == -1) {
        perror("shmctl");
        return -1;
    }
    return 0;
}
