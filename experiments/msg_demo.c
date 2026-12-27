#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "ipc.h"
#include "komunikaty.h"
#include "util.h"

#define KATALOG "/tmp/energia_msg_demo"

// dziecko wysyla dwa zgloszenia przez kolejke komunikatow, rodzic je odbiera
int main(void) {
    rmdir(KATALOG);
    SPRAWDZ(mkdir(KATALOG, 0700), "mkdir");

    key_t klucz = ipc_klucz(KATALOG, 'Z');
    SPRAWDZ(klucz, "ipc_klucz");

    int kol = msg_utworz(klucz);
    SPRAWDZ(kol, "msg_utworz");

    pid_t pid = fork();
    SPRAWDZ(pid, "fork");

    if (pid == 0) {
        int moja = msg_dolacz(klucz);
        SPRAWDZ(moja, "msg_dolacz");

        zgloszenie_t z1 = { MTYP_ZGLOSZENIE, ZGL_BRAK, 3, 1500 };
        zgloszenie_t z2 = { MTYP_ZGLOSZENIE, ZGL_POWROT, 3, 2800 };

        SPRAWDZ(msg_wyslij(moja, &z1, ZGL_ROZMIAR, 0), "msg_wyslij 1");
        SPRAWDZ(msg_wyslij(moja, &z2, ZGL_ROZMIAR, 0), "msg_wyslij 2");
        _exit(0);
    }

    for (int i = 0; i < 2; i++) {
        zgloszenie_t odebrane;
        ssize_t n = msg_odbierz(kol, &odebrane, ZGL_ROZMIAR, MTYP_ZGLOSZENIE, 0);
        SPRAWDZ(n, "msg_odbierz");
        printf("odebrano: typ=%d odbiorca=%d czas=%ld\n",
               odebrane.typ, odebrane.id_odbiorcy, odebrane.czas_ms);
    }

    waitpid(pid, NULL, 0);
    SPRAWDZ(msg_usun(kol), "msg_usun");
    rmdir(KATALOG);
    return 0;
}
