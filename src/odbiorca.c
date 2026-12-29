#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "wezel.h"
#include "ipc.h"
#include "log.h"

// odbiorca energii: zlicza pakiety w liczniku w pamieci dzielonej,
// zglasza awarie zasilania (gdy nie jest odlaczony za dlugi) oraz oplaca rachunki
// k.param: 0 = placi terminowo, 1..100 = % szansy na zwloke, -1 = celowy dluznik (do testu 3)
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_we != 1) {
        log_msg("odbiorca wymaga dokladnie 1 linii wejsciowej, otrzymano %d", k.n_we);
        wezel_stop(&k);
        return 1;
    }

    struct pollfd pfd;
    pfd.fd = wezel_otworz_linie(&k, k.we[0], O_RDONLY | O_NONBLOCK);
    if (pfd.fd == -1) return 1;
    pfd.events = POLLIN;

    log_msg("start, linia wejsciowa %d", k.we[0]);

    int jest_prad = 1;
    int wyslano_brak = 0;
    long brak_od = 0;
    long razem = 0;
    long ostatni_pakiet = czas_ms();
    long nast_tick = ostatni_pakiet + TICK_MS;
    int sprawny = 1;

    int do_zaplaty = 0;
    int ostatni_okres = 0;
    long termin_zaplaty_ms = 0;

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

        sem_lock(k.semid, SEM_MUTEX);
        int odlaczony = k.shm->m[k.id].odlaczony;
        sem_unlock(k.semid, SEM_MUTEX);

        if (r > 0) {
            pakiet_t p;
            ssize_t n;
            while ((n = read(pfd.fd, &p, sizeof p)) == (ssize_t)sizeof p) {
                // przy uszkodzonym przylaczu lub odcieciu za dlugi energia nie dociera do licznika
                if (!sprawny || odlaczony) continue;

                sem_lock(k.semid, SEM_MUTEX);
                k.shm->m[k.id].pobrane += p.moc;
                sem_unlock(k.semid, SEM_MUTEX);
                razem += p.moc;
                ostatni_pakiet = teraz;
            }
            if (n == -1 && errno != EAGAIN) perror("read");
        }

        // losowanie stanu przylacza raz na tick
        if (teraz >= nast_tick) {
            nast_tick = teraz + TICK_MS;
            sprawny = wezel_tick_awarii(&k);
        }

        // odbior wystawionych rachunkow zaadresowanych do tego odbiorcy (MTYP_RACHUNEK)
        rachunek_t rach;
        while (msg_odbierz(k.kol_kasa, &rach, RACH_ROZMIAR,
                           MTYP_RACHUNEK(k.id), IPC_NOWAIT) > 0) {
            do_zaplaty += rach.kwota;
            ostatni_okres = rach.nr_okresu;

            if (k.param < 0) {
                // tryb testowy dluznika: wstrzymanie wplaty az do fizycznego odciecia
                termin_zaplaty_ms = 0;
                log_msg("rachunek okres %d na %d zl - wstrzymano platnosc",
                        rach.nr_okresu, rach.kwota);
            } else if (k.param > 0 && (int)(rand_r(&k.seed) % 100) < k.param) {
                // losowa zwloka przekraczajaca termin platnosci kasy
                termin_zaplaty_ms = teraz + 14 * TICK_MS;
                log_msg("rachunek okres %d na %d zl - zaplata z opoznieniem",
                        rach.nr_okresu, rach.kwota);
            } else {
                // terminowa wplata
                termin_zaplaty_ms = teraz + TICK_MS;
                log_msg("rachunek okres %d na %d zl - zaplata w terminie",
                        rach.nr_okresu, rach.kwota);
            }
        }

        int brak_pradu = !sprawny || odlaczony || (teraz - ostatni_pakiet > T_BRAK_MS);

        if (brak_pradu && jest_prad) {
            jest_prad = 0;
            brak_od = teraz;
            if (odlaczony) {
                // odciecie za dlugi nie jest awaria sieci, brak zgloszenia do dyspozytora
                log_msg("utrata zasilania (odciecie za zaleglosci)");
                wyslano_brak = 0;
            } else {
                log_msg("utrata zasilania");
                wezel_zglos(&k, ZGL_BRAK);
                wyslano_brak = 1;
            }
        } else if (!brak_pradu && !jest_prad) {
            log_msg("zasilanie wrocilo po %ld ms", teraz - brak_od);
            jest_prad = 1;
            if (wyslano_brak) {
                wezel_zglos(&k, ZGL_POWROT);
                wyslano_brak = 0;
            }
        }

        // dluznik po fizycznym odlaczeniu reguluje zaleglosci po krotkiej chwili
        if (odlaczony && do_zaplaty > 0 &&
            (termin_zaplaty_ms == 0 || termin_zaplaty_ms > teraz + 2 * TICK_MS)) {
            termin_zaplaty_ms = teraz + 2 * TICK_MS;
        }

        if (do_zaplaty > 0 && termin_zaplaty_ms > 0 && teraz >= termin_zaplaty_ms) {
            rachunek_t wplata;
            wplata.mtype = MTYP_WPLATA;
            wplata.id_odbiorcy = k.id;
            wplata.nr_okresu = ostatni_okres;
            wplata.zuzycie = 0;
            wplata.kwota = do_zaplaty;

            if (msg_wyslij(k.kol_kasa, &wplata, RACH_ROZMIAR, IPC_NOWAIT) == 0) {
                log_msg("oplacono naleznosc: %d zl", do_zaplaty);
                do_zaplaty = 0;
                termin_zaplaty_ms = 0;
            }
        }
    }

    close(pfd.fd);
    log_msg("koniec: razem pobrano %ld", razem);
    wezel_stop(&k);
    return 0;
}
