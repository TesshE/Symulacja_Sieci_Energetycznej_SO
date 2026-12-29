#include <fcntl.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "wezel.h"
#include "log.h"

// co tick wysyla k.param pakietow (kazdy o mocy 1) na linie wyjsciowe
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_wy == 0) {
        log_msg("elektrownia bez linii wyjsciowych, oczekiwanie na koniec");
        wezel_czekaj_na_koniec();
        wezel_stop(&k);
        return 0;
    }

    // otwarcie wszystkich wyjsc w trybie nieblokujacym
    int fd[MAX_L];
    for (int i = 0; i < k.n_wy; i++) {
        fd[i] = wezel_otworz_linie(&k, k.wy[i], O_WRONLY | O_NONBLOCK);
        if (fd[i] == -1) return 1;
    }

    log_msg("start: %d pakietow na tick, %d linii wyjsciowych", k.param, k.n_wy);

    int nastepny = 0;
    long wyslane = 0, zgubione = 0;
    int tick = 0;
    struct timespec przerwa = { 0, TICK_MS * 1000000L };

    while (!g_koniec) {
        // w stanie awarii elektrownia wstrzymuje produkcje
        if (wezel_tick_awarii(&k)) {
            for (int i = 0; i < k.param; i++) {
                pakiet_t p;
                p.src_id = k.id;
                p.moc = 1;
                p.ts_ms = czas_ms();

                if (wezel_wyslij(&k, fd, &nastepny, &p) == 0) wyslane++;
                else zgubione++;
            }
        }

        tick++;
        if (tick % 10 == 0) {
            log_msg("tick %d: wyslane %ld, zgubione %ld", tick, wyslane, zgubione);
        }

        // przy SIGTERM nanosleep przerywa sie z EINTR i petla konczy prace
        nanosleep(&przerwa, NULL);
    }

    for (int i = 0; i < k.n_wy; i++) close(fd[i]);
    log_msg("koniec: wyslane %ld, zgubione %ld, wstrzymane LOTO %ld",
            wyslane, zgubione, k.zablokowane_loto);
    wezel_stop(&k);
    return 0;
}
