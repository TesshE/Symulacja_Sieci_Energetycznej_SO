#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "ipc.h"
#include "util.h"

#define KATALOG "/tmp/energia_demo"

// rodzic tworzy pamiec, dziecko sie do niej podlacza i cos wpisuje, rodzic to czyta
int main(void) {
    // ftok potrzebuje istniejacego pliku albo katalogu
    if (mkdir(KATALOG, 0700) == -1) {
        perror("mkdir");
        return 1;
    }
    key_t klucz = ipc_klucz(KATALOG, 'E');
    SPRAWDZ(klucz, "ipc_klucz");

    shm_t *shm = shm_utworz(klucz);
    SPRAWDZ_PTR(shm, "shm_utworz");

    shm->n_w = 6;
    shm->w[0].stan = STAN_OK;

    pid_t pid = fork();
    SPRAWDZ(pid, "fork");

    if (pid == 0) {
        // dziecko podlacza sie samo, tak jak zrobi to osobny program po exec
        shm_odlacz(shm);   // kopia wskaznika po fork, nie jest potrzebna
        shm_t *moja = shm_dolacz(klucz);
        SPRAWDZ_PTR(moja, "shm_dolacz");

        printf("dziecko widzi n_w = %d\n", moja->n_w);
        moja->w[0].stan = STAN_AWARIA;
        moja->m[3].pobrane = 123;

        shm_odlacz(moja);
        fflush(stdout);   // _exit nie oprozni bufora printf
        _exit(0);
    }

    waitpid(pid, NULL, 0);

    printf("rodzic: stan wezla 0 = %d (1 = awaria), licznik 3 = %ld\n",
           shm->w[0].stan, shm->m[3].pobrane);

    shm_odlacz(shm);
    SPRAWDZ(shm_usun(klucz), "shm_usun");
    rmdir(KATALOG);
    return 0;
}
