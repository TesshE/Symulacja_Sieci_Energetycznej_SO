#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <sys/wait.h>
#include "pakiet.h"

#define TIMEOUT_MS 300

// dziecko = elektrownia, rodzic = odbiorca
// brak pakietow przez 300 ms w poll oznacza zanik napiecia
int main(void) {
    int fd[2];
    if (pipe(fd) == -1) {
        perror("pipe");
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // proces elektrowni
        close(fd[0]);
        pakiet_t p = { 1, 10, 0 };

        for (int i = 0; i < 3; i++) {
            if (write(fd[1], &p, sizeof p) == -1) perror("write");
            usleep(100000);
        }
        // jednosekundowa przerwa w dostawie energii
        sleep(1);
        for (int i = 0; i < 2; i++) {
            if (write(fd[1], &p, sizeof p) == -1) perror("write");
            usleep(100000);
        }
        close(fd[1]);
        _exit(0);
    }

    // proces odbiorcy
    close(fd[1]);

    struct pollfd pfd;
    pfd.fd = fd[0];
    pfd.events = POLLIN;   // oczekiwanie na dane do odczytu

    int jest_prad = 1;
    while (1) {
        int r = poll(&pfd, 1, TIMEOUT_MS);

        if (r == -1) {
            if (errno == EINTR) continue;   // ponowienie po przerwaniu sygnalem
            perror("poll");
            break;
        }

        if (r == 0) {
            // uplynal czas oczekiwania bez zadnego pakietu
            if (jest_prad) {
                printf("brak napiecia!\n");
                jest_prad = 0;
            }
            continue;
        }

        pakiet_t p;
        ssize_t n = read(fd[0], &p, sizeof p);
        if (n == 0) {
            printf("elektrownia zamknela linie\n");
            break;
        }
        if (n == -1) {
            perror("read");
            break;
        }

        if (!jest_prad) {
            printf("napiecie wrocilo\n");
            jest_prad = 1;
        }
        printf("pakiet, moc %d\n", p.moc);
    }

    close(fd[0]);
    waitpid(pid, NULL, 0);
    return 0;
}
