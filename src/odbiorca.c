#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
#include "wezel.h"
#include "ipc.h"
#include "log.h"

// odbiera pakiety z jednej linii, zlicza je w liczniku w pamieci dzielonej
// jak przez T_BRAK_MS nic nie przyjdzie (albo przylacze jest zepsute),
// to loguje utrate zasilania i zglasza to dyspozytorowi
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
    long ostatni_pakiet = czas_ms();
    long nast_tick = czas_ms() + TICK_MS;
    int sprawny = 1;      // 0 = awaria przylacza

    while (!g_koniec) {
        if (g_odczyt) {
            g_odczyt = 0;
            sem_lock(k.semid, SEM_MUTEX);
            k.shm->m[k.id].pobrane = razem;
            sem_unlock(k.semid, SEM_MUTEX);
            log_msg("zdalny odczyt licznika (SIGUSR1): %ld", razem);
        }

        int r = poll(&pfd, 1, TICK_MS);
        if (r == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        long teraz = czas_ms();

        if (r > 0) {
            pakiet_t p;
            ssize_t n;
            while ((n = read(pfd.fd, &p, sizeof p)) == (ssize_t)sizeof p) {
                if (!sprawny) continue;   // przylacze zepsute, pakiety przepadaja

                sem_lock(k.semid, SEM_MUTEX);
                k.shm->m[k.id].pobrane += p.moc;
                sem_unlock(k.semid, SEM_MUTEX);
                razem += p.moc;
                ostatni_pakiet = teraz;
            }
            if (n == -1 && errno != EAGAIN) perror("read");
        }

        // raz na tick sprawdzam, czy przylacze sie nie zepsulo
        while (teraz >= nast_tick) {
            nast_tick += TICK_MS;
            sprawny = wezel_tick_awarii(&k);
        }

        int brak_pradu = !sprawny || (teraz - ostatni_pakiet > T_BRAK_MS);

        if (brak_pradu && jest_prad) {
            log_msg("utrata zasilania");
            jest_prad = 0;
            brak_od = teraz;
            wezel_zglos(&k, ZGL_BRAK);
        } else if (!brak_pradu && !jest_prad) {
            log_msg("zasilanie wrocilo po %ld ms", teraz - brak_od);
            jest_prad = 1;
            wezel_zglos(&k, ZGL_POWROT);
        }
    }

    log_msg("koniec: razem pobrano %ld", razem);
    wezel_stop(&k);
    return 0;
}
