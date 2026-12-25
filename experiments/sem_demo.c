#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "ipc.h"
#include "util.h"

#define KATALOG "/tmp/energia_demo"
#define DZIECI 4
#define POWTORZEN 50000

// kilka procesow zwieksza ten sam licznik w pamieci dzielonej
// uruchom: ./bin/exp_sem_demo bez   albo   ./bin/exp_sem_demo z
int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "bez") != 0 && strcmp(argv[1], "z") != 0)) {
        fprintf(stderr, "uzycie: %s bez|z\n", argv[0]);
        return 1;
    }
    int z_mutexem = (strcmp(argv[1], "z") == 0);

    SPRAWDZ(mkdir(KATALOG, 0700), "mkdir");
    key_t klucz = ipc_klucz(KATALOG, 'E');
    SPRAWDZ(klucz, "ipc_klucz");

    shm_t *shm = shm_utworz(klucz);
    SPRAWDZ_PTR(shm, "shm_utworz");
    int semid = sem_utworz(klucz, 1);
    SPRAWDZ(semid, "sem_utworz");

    for (int d = 0; d < DZIECI; d++) {
        pid_t pid = fork();
        SPRAWDZ(pid, "fork");
        if (pid == 0) {
            shm_t *moja = shm_dolacz(klucz);
            SPRAWDZ_PTR(moja, "shm_dolacz");
            int sem = sem_dolacz(klucz);
            SPRAWDZ(sem, "sem_dolacz");

            for (int i = 0; i < POWTORZEN; i++) {
                if (z_mutexem) sem_lock(sem, SEM_MUTEX);
                moja->m[0].pobrane++;    // czyta, dodaje, zapisuje - 3 kroki
                if (z_mutexem) sem_unlock(sem, SEM_MUTEX);
            }
            shm_odlacz(moja);
            _exit(0);
        }
    }

    for (int d = 0; d < DZIECI; d++) wait(NULL);

    printf("powinno byc %d, jest %ld\n", DZIECI * POWTORZEN, shm->m[0].pobrane);

    shm_odlacz(shm);
    shm_usun(klucz);
    sem_usun(semid);
    rmdir(KATALOG);
    return 0;
}
