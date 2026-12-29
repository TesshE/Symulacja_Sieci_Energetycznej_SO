#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#include "log.h"
#include "pakiet.h"

#define ILE_PAKIETOW 5

// biezacy czas w ms
static long teraz_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

// rodzic = elektrownia, dziecko = odbiorca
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
        // proces odbiorcy
        close(fd[1]);
        log_init("odbiorca");

        pakiet_t p;
        long suma = 0;
        ssize_t n;
        while ((n = read(fd[0], &p, sizeof p)) > 0) {
            if (n != sizeof p) {
                log_msg("niepelny pakiet (%zd bajtow)", n);
                break;
            }
            suma += p.moc;
            log_msg("pakiet od zrodla %d, moc %d", p.src_id, p.moc);
        }
        log_msg("koniec, suma mocy = %ld", suma);

        log_close();
        close(fd[0]);
        _exit(0);
    }

    // proces elektrowni
    close(fd[0]);
    log_init("elektrownia");

    for (int i = 1; i <= ILE_PAKIETOW; i++) {
        pakiet_t p;
        p.src_id = 1;
        p.moc = i * 10;
        p.ts_ms = teraz_ms();
        if (write(fd[1], &p, sizeof p) == -1) {
            perror("write");
            break;
        }
        log_msg("wyslano pakiet, moc %d", p.moc);
        usleep(100000);   // 100 ms odstepu dla czytelnosci kolejnosci w logach
    }

    // zamkniecie konca do pisania przekazuje odbiorcy EOF
    close(fd[1]);
    log_close();
    waitpid(pid, NULL, 0);
    return 0;
}
