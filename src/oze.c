#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "wezel.h"
#include "log.h"

// czas utrzymywania sie zalamania pogody po sygnale SIGUSR2 (w tickach)
#define ZALAMANIE_TICKOW 50
#define ZMIANA_POGODY_CO 5

// odnawialne zrodlo energii (farma PV / wiatrowa):
// generacja zalezy od losowych warunkow pogodowych, a po SIGUSR2 gwaltownie spada
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_wy == 0) {
        log_msg("oze bez linii wyjsciowych, oczekiwanie na koniec");
        wezel_czekaj_na_koniec();
        wezel_stop(&k);
        return 0;
    }

    int moc_max = (k.param > 0) ? k.param : 10;

    int fd[MAX_L];
    for (int i = 0; i < k.n_wy; i++) {
        fd[i] = wezel_otworz_linie(&k, k.wy[i], O_WRONLY | O_NONBLOCK);
        if (fd[i] == -1) return 1;
    }

    int pogoda_proc = 80;       // aktualne warunki pogodowe w procentach (0..100)
    int zalamanie_pozostalo = 0;
    int nastepny = 0;
    long wyslane = 0, zgubione = 0;
    int tick = 0;
    struct timespec przerwa = { 0, TICK_MS * 1000000L };

    log_msg("start OZE: moc maksymalna %d pak./tick, %d linii wyjsciowych",
            moc_max, k.n_wy);

    while (!g_koniec) {
        int dziala = wezel_tick_awarii(&k);

        if (g_pogoda) {
            g_pogoda = 0;
            zalamanie_pozostalo = ZALAMANIE_TICKOW;
            pogoda_proc = 0;
            log_msg("SIGUSR2: nagle zalamanie pogody - spadek generacji OZE do 0%%");
        } else if (zalamanie_pozostalo > 0) {
            zalamanie_pozostalo--;
            if (zalamanie_pozostalo == 0) {
                pogoda_proc = 60 + (int)(rand_r(&k.seed) % 41);
                log_msg("poprawa pogody po zalamaniu: generacja %d%%", pogoda_proc);
            }
        } else if (tick % ZMIANA_POGODY_CO == 0) {
            // naturalne wahania wiatru i naslonecznienia w przedziale 60..100%
            pogoda_proc = 60 + (int)(rand_r(&k.seed) % 41);
        }

        if (dziala && pogoda_proc > 0) {
            int ile = (moc_max * pogoda_proc + 50) / 100;
            if (ile < 1) ile = 1;

            for (int i = 0; i < ile; i++) {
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
            log_msg("tick %d: pogoda %d%%, wyslane %ld, zgubione %ld",
                    tick, pogoda_proc, wyslane, zgubione);
        }

        nanosleep(&przerwa, NULL);
    }

    for (int i = 0; i < k.n_wy; i++) close(fd[i]);
    log_msg("koniec OZE: wyslane %ld, zgubione %ld, wstrzymane LOTO %ld",
            wyslane, zgubione, k.zablokowane_loto);
    wezel_stop(&k);
    return 0;
}
