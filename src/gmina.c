#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "wezel.h"
#include "ipc.h"
#include "log.h"

#define MAX_LAMP       32
#define DOMYSLNE_LAMPY 10

typedef struct {
    int             nr;          // numer lampy 1..n_lamp
    int             porcje;      // oczekujace impulsy energii z poprzedniego ogniwa
    int             uszkodzona;  // 1 = przerwanie ciaglosci obwodu w tej lampie
    int             swieci;      // 1 = ma zasilanie, 0 = zarejestrowano brak zasilania
    long            zuzyte;      // energia zuzyta przez te lampe
    pthread_cond_t  cond;
} lampa_t;

static kontekst_t      g_k;
static lampa_t         g_lampy[MAX_LAMP];
static int             g_n_lamp = 0;
static int             g_koniec_watkow = 0;
static long            g_razem = 0;
static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;

// wyznaczenie bezwzglednego terminu dla pthread_cond_timedwait (zegar monotoniczny)
static void termin_za_ms(struct timespec *ts, int ms) {
    clock_gettime(CLOCK_MONOTONIC, ts);
    ts->tv_sec += ms / 1000;
    ts->tv_nsec += (ms % 1000) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

// watek pojedynczej lampy ulicznej w polaczeniu szeregowym (lampa i zasila lampe i+1)
static void *watek_lampy(void *arg) {
    int idx = *(int *)arg;
    int nr = g_lampy[idx].nr;

    struct timespec limit;
    termin_za_ms(&limit, T_BRAK_MS);

    pthread_mutex_lock(&g_mtx);
    while (!g_koniec_watkow) {
        if (g_lampy[idx].uszkodzona) {
            g_lampy[idx].porcje = 0;   // przerwa w obwodzie nie przepuszcza energii dalej
            if (g_lampy[idx].swieci) {
                g_lampy[idx].swieci = 0;
                pthread_mutex_unlock(&g_mtx);
                log_msg("lampa %d: brak zasilania (przerwana ciaglosc)", nr);
                pthread_mutex_lock(&g_mtx);
            } else {
                pthread_cond_wait(&g_lampy[idx].cond, &g_mtx);
            }
            continue;
        }

        if (g_lampy[idx].porcje > 0) {
            int ile = g_lampy[idx].porcje;
            g_lampy[idx].porcje = 0;

            int wrocilo = !g_lampy[idx].swieci;
            g_lampy[idx].swieci = 1;
            g_lampy[idx].zuzyte += ile;
            g_razem += ile;
            termin_za_ms(&limit, T_BRAK_MS);

            // przekazanie energii do kolejnej lampy w szeregu
            if (idx + 1 < g_n_lamp) {
                g_lampy[idx + 1].porcje += ile;
                pthread_cond_signal(&g_lampy[idx + 1].cond);
            }
            pthread_mutex_unlock(&g_mtx);

            if (wrocilo) {
                log_msg("lampa %d: zasilanie wrocilo", nr);
            }

            // naliczenie zuzycia na wspolny licznik gminy w pamieci dzielonej
            sem_lock(g_k.semid, SEM_MUTEX);
            g_k.shm->m[g_k.id].pobrane += ile;
            sem_unlock(g_k.semid, SEM_MUTEX);

            pthread_mutex_lock(&g_mtx);
            continue;
        }

        // brak oczekujacych porcji: odmierzenie T_BRAK_MS do wykrycia zaniku zasilania
        if (g_lampy[idx].swieci) {
            int rc = pthread_cond_timedwait(&g_lampy[idx].cond, &g_mtx, &limit);
            if (rc == ETIMEDOUT && g_lampy[idx].porcje == 0 && !g_koniec_watkow) {
                g_lampy[idx].swieci = 0;
                pthread_mutex_unlock(&g_mtx);
                log_msg("lampa %d: brak zasilania", nr);
                pthread_mutex_lock(&g_mtx);
            }
        } else {
            pthread_cond_wait(&g_lampy[idx].cond, &g_mtx);
        }
    }
    pthread_mutex_unlock(&g_mtx);
    return NULL;
}

// proces gminy: zasila szereg watkow lamp ulicznych i reguluje rachunki zbiorcze
// k.param = liczba lamp (domyslnie 10); ujemne p_awarii -N przerywa ciaglosc w N-tej lampie
int main(int argc, char **argv) {
    if (wezel_start(argc, argv, &g_k) == -1) return 1;

    if (g_k.n_we != 1) {
        log_msg("gmina wymaga dokladnie 1 linii wejsciowej, otrzymano %d", g_k.n_we);
        wezel_stop(&g_k);
        return 1;
    }

    g_n_lamp = (g_k.param > 0) ? g_k.param : DOMYSLNE_LAMPY;
    if (g_n_lamp > MAX_LAMP) g_n_lamp = MAX_LAMP;

    struct pollfd pfd;
    pfd.fd = wezel_otworz_linie(&g_k, g_k.we[0], O_RDONLY | O_NONBLOCK);
    if (pfd.fd == -1) return 1;
    pfd.events = POLLIN;

    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);

    int indeksy[MAX_LAMP];
    pthread_t watki[MAX_LAMP];
    int wymuszona_lampa = 0;
    if (g_k.p_awarii < 0 && -g_k.p_awarii <= g_n_lamp) {
        wymuszona_lampa = -g_k.p_awarii;   // numer lampy 1..g_n_lamp
        g_k.p_awarii = 0;
    }

    for (int i = 0; i < g_n_lamp; i++) {
        memset(&g_lampy[i], 0, sizeof g_lampy[i]);
        g_lampy[i].nr = i + 1;
        g_lampy[i].swieci = 1;
        if (wymuszona_lampa == i + 1) {
            g_lampy[i].uszkodzona = 1;
        }
        pthread_cond_init(&g_lampy[i].cond, &attr);
        indeksy[i] = i;
    }
    pthread_condattr_destroy(&attr);

    for (int i = 0; i < g_n_lamp; i++) {
        if (pthread_create(&watki[i], NULL, watek_lampy, &indeksy[i]) != 0) {
            perror("pthread_create");
            g_koniec_watkow = 1;
            g_n_lamp = i;
            break;
        }
    }

    log_msg("start gminy: %d lamp ulicznych w szeregu, linia %d", g_n_lamp, g_k.we[0]);
    if (wymuszona_lampa > 0) {
        log_msg("uszkodzenie obwodu w lampie %d", wymuszona_lampa);
    }

    int jest_prad = 1;
    int wyslano_brak = 0;
    long brak_od = 0;
    long ostatni_pakiet = czas_ms();
    long nast_tick = ostatni_pakiet + TICK_MS;

    while (!g_koniec) {
        if (g_odczyt) {
            g_odczyt = 0;
            sem_lock(g_k.semid, SEM_MUTEX);
            long stan_shm = g_k.shm->m[g_k.id].pobrane;
            sem_unlock(g_k.semid, SEM_MUTEX);
            log_msg("zdalny odczyt licznika gminy (SIGUSR1): %ld", stan_shm);
        }

        int r = poll(&pfd, 1, TICK_MS);
        if (r == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        long teraz = czas_ms();

        sem_lock(g_k.semid, SEM_MUTEX);
        int odlaczony = g_k.shm->m[g_k.id].odlaczony;
        sem_unlock(g_k.semid, SEM_MUTEX);

        if (r > 0) {
            pakiet_t p;
            ssize_t n;
            int suma_wejscia = 0;
            while ((n = read(pfd.fd, &p, sizeof p)) == (ssize_t)sizeof p) {
                if (odlaczony) continue;
                suma_wejscia += p.moc;
                ostatni_pakiet = teraz;
            }
            if (n == -1 && errno != EAGAIN) perror("read");

            // podanie energii na pierwsza lampe w szeregu
            if (suma_wejscia > 0 && g_n_lamp > 0) {
                pthread_mutex_lock(&g_mtx);
                g_lampy[0].porcje += suma_wejscia;
                pthread_cond_signal(&g_lampy[0].cond);
                pthread_mutex_unlock(&g_mtx);
            }
        }

        // ewentualna losowa usterka wybranej lampy w obwodzie
        if (teraz >= nast_tick) {
            nast_tick = teraz + TICK_MS;
            if (g_k.p_awarii > 0 && g_n_lamp > 0 &&
                (int)(rand_r(&g_k.seed) % 10000) < g_k.p_awarii) {
                int los = (int)(rand_r(&g_k.seed) % (unsigned)g_n_lamp);
                pthread_mutex_lock(&g_mtx);
                if (!g_lampy[los].uszkodzona) {
                    g_lampy[los].uszkodzona = 1;
                    pthread_cond_signal(&g_lampy[los].cond);
                    pthread_mutex_unlock(&g_mtx);
                    log_msg("losowa awaria ciaglosci w lampie %d", los + 1);
                } else {
                    pthread_mutex_unlock(&g_mtx);
                }
            }
        }

        // odbior i natychmiastowe oplacanie rachunkow zbiorczych samorzadu
        rachunek_t rach;
        while (msg_odbierz(g_k.kol_kasa, &rach, RACH_ROZMIAR,
                           MTYP_RACHUNEK(g_k.id), IPC_NOWAIT) > 0) {
            log_msg("otrzymano rachunek zbiorczy okres %d: zuzycie %ld, kwota %d zl",
                    rach.nr_okresu, rach.zuzycie, rach.kwota);

            rachunek_t wplata = { MTYP_WPLATA, g_k.id, rach.nr_okresu, 0, rach.kwota };
            if (msg_wyslij(g_k.kol_kasa, &wplata, RACH_ROZMIAR, IPC_NOWAIT) == 0) {
                log_msg("oplacono rachunek zbiorczy: %d zl", rach.kwota);
            }
        }

        int brak_z_sieci = odlaczony || (teraz - ostatni_pakiet > T_BRAK_MS);
        if (brak_z_sieci && jest_prad) {
            jest_prad = 0;
            brak_od = teraz;
            if (!odlaczony) {
                log_msg("utrata zasilania obwodu gminy");
                wezel_zglos(&g_k, ZGL_BRAK);
                wyslano_brak = 1;
            }
        } else if (!brak_z_sieci && !jest_prad) {
            log_msg("zasilanie obwodu gminy wrocilo po %ld ms", teraz - brak_od);
            jest_prad = 1;
            if (wyslano_brak) {
                wezel_zglos(&g_k, ZGL_POWROT);
                wyslano_brak = 0;
            }
        }
    }

    // bezpieczne zakonczenie wszystkich watkow lamp
    pthread_mutex_lock(&g_mtx);
    g_koniec_watkow = 1;
    for (int i = 0; i < g_n_lamp; i++) {
        pthread_cond_signal(&g_lampy[i].cond);
    }
    pthread_mutex_unlock(&g_mtx);

    for (int i = 0; i < g_n_lamp; i++) {
        pthread_join(watki[i], NULL);
        pthread_cond_destroy(&g_lampy[i].cond);
        log_msg("podsumowanie lampy %d: zuzyto %ld", i + 1, g_lampy[i].zuzyte);
    }
    pthread_mutex_destroy(&g_mtx);

    close(pfd.fd);
    log_msg("koniec: razem pobrano %ld", g_razem);
    wezel_stop(&g_k);
    return 0;
}
