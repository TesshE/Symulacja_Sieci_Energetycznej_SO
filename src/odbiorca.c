#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
#include "wezel.h"
#include "ipc.h"
#include "log.h"

// odbiera pakiety z jednej linii, zlicza je w liczniku w pamieci dzielonej
// jak przez T_BRAK_MS nic nie przyjdzie, to loguje utrate zasilania
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_we != 1) {
        log_msg("odbiorca ma miec dokladnie 1 linie wejsciowa, a ma %d", k.n_we);
        wezel_stop(&k);
        return 1;
    }

    struct pollfd pfd;
    pfd.fd = wezel_otworz_linie(&k, k.we[0], O_RDONLY | O_NONBLOCK);
    if (pfd.fd == -1) return 1;
    pfd.events = POLLIN;

    log_msg("start, linia wejsciowa %d", k.we[0]);

    int jest_prad = 1;
    long brak_od = 0;
    long razem = 0;

    while (!g_koniec) {
        int r = poll(&pfd, 1, T_BRAK_MS);

        if (r == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        if (r == 0) {
            // minal timeout bez pakietu
            if (jest_prad) {
                log_msg("utrata zasilania (brak pakietow przez %d ms)", T_BRAK_MS);
                jest_prad = 0;
                brak_od = czas_ms();
            }
            continue;
        }

        pakiet_t p;
        ssize_t n;
        int bylo = 0;
        while ((n = read(pfd.fd, &p, sizeof p)) == (ssize_t)sizeof p) {
            sem_lock(k.semid, SEM_MUTEX);
            k.shm->m[k.id].pobrane += p.moc;
            sem_unlock(k.semid, SEM_MUTEX);
            razem += p.moc;
            bylo = 1;
        }
        if (n == -1 && errno != EAGAIN) perror("read");

        if (bylo && !jest_prad) {
            log_msg("zasilanie wrocilo po %ld ms", czas_ms() - brak_od);
            jest_prad = 1;
        }
    }

    log_msg("koniec: razem pobrano %ld", razem);
    wezel_stop(&k);
    return 0;
}
