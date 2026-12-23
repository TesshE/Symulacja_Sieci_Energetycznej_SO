#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "pakiet.h"

#define SCIEZKA "/tmp/energia_demo_fifo"

int main(void) {
    // 1. tworze FIFO (plik w systemie plikow, ale dane ida przez pamiec jadra)
    unlink(SCIEZKA);   // jak zostalo po poprzednim uruchomieniu
    if (mkfifo(SCIEZKA, 0600) == -1) {
        perror("mkfifo");
        return 1;
    }

    // 2. otwieram oba konce. Czytelnik pierwszy, bo open do pisania
    //    z O_NONBLOCK konczy sie bledem ENXIO, jesli nikt nie czyta.
    int fd_r = open(SCIEZKA, O_RDONLY | O_NONBLOCK);
    if (fd_r == -1) {
        perror("open read");
        return 1;
    }
    int fd_w = open(SCIEZKA, O_WRONLY | O_NONBLOCK);
    if (fd_w == -1) {
        perror("open write");
        return 1;
    }

    // 3. pusty FIFO + O_NONBLOCK: read nie czeka, tylko zwraca -1 z EAGAIN
    pakiet_t p;
    ssize_t n = read(fd_r, &p, sizeof p);
    if (n == -1 && errno == EAGAIN) {
        printf("pusty FIFO: brak pakietow (EAGAIN), tak wykryjemy brak napiecia\n");
    }

    // 4. jeden pakiet tam i z powrotem
    pakiet_t wysylany = { 1, 50, 0 };
    if (write(fd_w, &wysylany, sizeof wysylany) == -1) {
        perror("write");
        return 1;
    }
    n = read(fd_r, &p, sizeof p);
    if (n == sizeof p) {
        printf("odebralem pakiet: src_id=%d moc=%d\n", p.src_id, p.moc);
    }

    // 5. zapycham FIFO, nikt nie czyta, wiec w koncu write da EAGAIN
    int ile = 0;
    while (write(fd_w, &wysylany, sizeof wysylany) == (ssize_t)sizeof wysylany) {
        ile++;
    }
    if (errno == EAGAIN) {
        printf("FIFO pelne po %d pakietach (%d bajtow), kolejny pakiet by sie zgubil\n",
               ile, ile * (int)sizeof wysylany);
    } else {
        perror("write");
    }

    // 6. zamykam oba konce i probuje otworzyc do pisania bez czytelnika
    close(fd_r);
    close(fd_w);
    fd_w = open(SCIEZKA, O_WRONLY | O_NONBLOCK);
    if (fd_w == -1 && errno == ENXIO) {
        printf("open do pisania bez czytelnika: ENXIO\n");
    } else if (fd_w != -1) {
        close(fd_w);
    }

    // 7. sprzatanie
    if (unlink(SCIEZKA) == -1) {
        perror("unlink");
        return 1;
    }
    return 0;
}
