#include "ipc.h"
#include <stdio.h>
#include <string.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <errno.h>

key_t ipc_klucz(const char *sciezka, int proj) {
    key_t k = ftok(sciezka, proj);
    if (k == -1) perror("ftok");
    return k;
}

shm_t *shm_utworz(key_t klucz) {
    // IPC_EXCL gwarantuje swiezy segment bez pozostalosci z poprzednich uruchomien
    int id = shmget(klucz, sizeof(shm_t), IPC_CREAT | IPC_EXCL | 0600);
    if (id == -1) {
        perror("shmget");
        return NULL;
    }

    shm_t *p = shmat(id, NULL, 0);
    if (p == (void *)-1) {
        perror("shmat");
        shmctl(id, IPC_RMID, NULL);   // usuniecie segmentu przy bledzie podlaczenia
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

void fifo_sciezka(const char *katalog, int id, char *buf, size_t rozmiar) {
    snprintf(buf, rozmiar, "%s/L%d", katalog, id);
}

// unia wymagana przez semctl na Linuksie
union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

int sem_utworz(key_t klucz, int ile) {
    int id = semget(klucz, ile, IPC_CREAT | IPC_EXCL | 0600);
    if (id == -1) {
        perror("semget");
        return -1;
    }

    // kazdy semafor startuje z wartoscia 1 (zasob wolny)
    union semun arg;
    arg.val = 1;
    for (int i = 0; i < ile; i++) {
        if (semctl(id, i, SETVAL, arg) == -1) {
            perror("semctl SETVAL");
            semctl(id, 0, IPC_RMID);
            return -1;
        }
    }
    return id;
}

int sem_dolacz(key_t klucz) {
    int id = semget(klucz, 0, 0600);
    if (id == -1) perror("semget (dolacz)");
    return id;
}

// zmiana wartosci semafora o podana liczbe (-1 opuszcza, +1 podnosi)
static int sem_zmien(int semid, int nr, int zmiana) {
    struct sembuf op;
    op.sem_num = nr;
    op.sem_op = (short)zmiana;
    op.sem_flg = SEM_UNDO;   // automatyczne cofniecie przy naglym zakonczeniu procesu

    while (semop(semid, &op, 1) == -1) {
        if (errno == EINTR) continue;   // ponowienie po przerwaniu sygnalem
        perror("semop");
        return -1;
    }
    return 0;
}

int sem_lock(int semid, int nr) {
    return sem_zmien(semid, nr, -1);
}

int sem_trylock(int semid, int nr) {
    struct sembuf op;
    op.sem_num = (unsigned short)nr;
    op.sem_op = -1;
    op.sem_flg = IPC_NOWAIT | SEM_UNDO;

    if (semop(semid, &op, 1) == -1) {
        if (errno != EAGAIN && errno != EINTR) perror("semop trylock");
        return -1;
    }
    return 0;
}

int sem_unlock(int semid, int nr) {
    return sem_zmien(semid, nr, 1);
}

int sem_ustaw(int semid, int nr, int wartosc) {
    union semun arg;
    arg.val = wartosc;
    if (semctl(semid, nr, SETVAL, arg) == -1) {
        perror("semctl SETVAL");
        return -1;
    }
    return 0;
}

int sem_usun(int semid) {
    if (semctl(semid, 0, IPC_RMID) == -1) {
        perror("semctl IPC_RMID");
        return -1;
    }
    return 0;
}

int msg_utworz(key_t klucz) {
    int id = msgget(klucz, IPC_CREAT | IPC_EXCL | 0600);
    if (id == -1) perror("msgget");
    return id;
}

int msg_dolacz(key_t klucz) {
    int id = msgget(klucz, 0600);
    if (id == -1) perror("msgget (dolacz)");
    return id;
}

int msg_wyslij(int id, const void *msg, size_t rozmiar, int flagi) {
    while (msgsnd(id, msg, rozmiar, flagi) == -1) {
        if (errno == EINTR) continue;
        if (errno != EAGAIN) perror("msgsnd");
        return -1;
    }
    return 0;
}

ssize_t msg_odbierz(int id, void *msg, size_t rozmiar, long typ, int flagi) {
    ssize_t n = msgrcv(id, msg, rozmiar, typ, flagi);
    if (n == -1 && errno != EINTR && errno != ENOMSG) perror("msgrcv");
    return n;
}

int msg_usun(int id) {
    if (msgctl(id, IPC_RMID, NULL) == -1) {
        perror("msgctl IPC_RMID");
        return -1;
    }
    return 0;
}
