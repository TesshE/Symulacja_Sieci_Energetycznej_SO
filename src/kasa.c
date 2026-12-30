#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/time.h>
#include "config.h"
#include "dane.h"
#include "ipc.h"
#include "komunikaty.h"
#include "wezel.h"
#include "log.h"
#include "util.h"

// czas na oplacenie rachunku przed wyslaniem zlecenia odlaczenia do montera
#define TERMIN_PLATNOSCI_MS (7 * TICK_MS)

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_rozlicz = 0;
static volatile sig_atomic_t g_budzik = 0;

static void obsluga_sigterm(int sig) {
    (void)sig;
    g_stop = 1;
    alarm(1);
}

static void obsluga_sigusr1(int sig) {
    (void)sig;
    g_rozlicz = 1;
}

static void obsluga_budzik(int sig) {
    (void)sig;
    g_budzik = 1;
}

static void ustaw_budzik_ms(long ms) {
    struct itimerval it;
    memset(&it, 0, sizeof it);
    if (ms > 0) {
        it.it_value.tv_sec = ms / 1000;
        it.it_value.tv_usec = (ms % 1000) * 1000;
        it.it_interval.tv_sec = 0;
        it.it_interval.tv_usec = 50000;
    }
    SPRAWDZ(setitimer(ITIMER_REAL, &it, NULL), "setitimer kasa");
}

static int czy_klient(int typ) {
    return typ == TYP_ODBIORCA || typ == TYP_GMINA;
}

// odczyt licznikow z pamieci dzielonej i wysylka rachunkow do odbiorcow oraz gmin
static void wystaw_rachunki(const siec_cfg_t *siec, shm_t *shm, int semid,
                            int kol_kasa, int nr_okresu, long *poprzedni,
                            long *termin, const int *zlecono_odl) {
    long zuzycie[MAX_W] = {0};
    int kwota[MAX_W] = {0};
    int saldo[MAX_W] = {0};

    sem_lock(semid, SEM_MUTEX);
    for (int i = 0; i < siec->n_w; i++) {
        if (!czy_klient(siec->w[i].typ)) continue;
        long stan = shm->m[i].pobrane;
        long nowe = stan - poprzedni[i];
        if (nowe < 0) nowe = 0;
        poprzedni[i] = stan;

        zuzycie[i] = nowe;
        kwota[i] = (int)(nowe * CENA_PAKIETU);
        shm->m[i].naleznosc += kwota[i];
        saldo[i] = shm->m[i].naleznosc;
    }
    sem_unlock(semid, SEM_MUTEX);

    long teraz = czas_ms();
    for (int i = 0; i < siec->n_w; i++) {
        if (!czy_klient(siec->w[i].typ)) continue;
        if (zuzycie[i] <= 0) {
            log_msg("okres %d: %s (id %d) zuzycie 0, brak rachunku",
                    nr_okresu, siec->w[i].nazwa, i);
            continue;
        }

        rachunek_t r;
        r.mtype = MTYP_RACHUNEK(i);
        r.id_odbiorcy = i;
        r.nr_okresu = nr_okresu;
        r.zuzycie = zuzycie[i];
        r.kwota = kwota[i];

        if (msg_wyslij(kol_kasa, &r, RACH_ROZMIAR, IPC_NOWAIT) == 0) {
            log_msg("okres %d: rachunek dla %s (id %d): zuzycie %ld, kwota %d zl (saldo %d zl)",
                    nr_okresu, siec->w[i].nazwa, i, zuzycie[i], kwota[i], saldo[i]);
            if (termin[i] == 0 && !zlecono_odl[i]) {
                termin[i] = teraz + TERMIN_PLATNOSCI_MS;
            }
        } else {
            log_msg("okres %d: blad wysylki rachunku dla %s", nr_okresu, siec->w[i].nazwa);
        }
    }
}

// przyjecie wplaty i ewentualne zlecenie ponownego podlaczenia po splacie dlugu
static void przyjmij_wplate(const siec_cfg_t *siec, shm_t *shm, int semid,
                            int kol_zlec, const rachunek_t *w,
                            long *termin, int *zlecono_odl) {
    int id = w->id_odbiorcy;
    if (id < 0 || id >= siec->n_w || !czy_klient(siec->w[id].typ)) return;

    sem_lock(semid, SEM_MUTEX);
    shm->m[id].naleznosc -= w->kwota;
    if (shm->m[id].naleznosc < 0) shm->m[id].naleznosc = 0;
    int zostalo = shm->m[id].naleznosc;
    int odlaczony = shm->m[id].odlaczony;
    sem_unlock(semid, SEM_MUTEX);

    log_msg("wplata od %s (id %d): %d zl (pozostalo %d zl)",
            siec->w[id].nazwa, id, w->kwota, zostalo);

    if (zostalo == 0) {
        termin[id] = 0;
        if (zlecono_odl[id] || odlaczony) {
            zlecono_odl[id] = 0;
            zlecenie_t zl = { PRIO_WINDYKACJA, ZLEC_PODLACZ, id };
            if (msg_wyslij(kol_zlec, &zl, ZLEC_ROZMIAR, IPC_NOWAIT) == 0) {
                log_msg("splata zadluzenia %s (id %d) - zlecenie ponownego podlaczenia",
                        siec->w[id].nazwa, id);
            }
        }
    }
}

// uruchomienie: ./bin/kasa <katalog> <plik.conf>
int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "uzycie: %s katalog plik.conf\n", argv[0]);
        return 1;
    }

    const char *katalog = argv[1];
    siec_cfg_t siec;
    if (config_wczytaj(argv[2], &siec) == -1) return 1;
    if (log_init("kasa") == -1) return 1;

    key_t k_shm = ipc_klucz(katalog, 'M');
    key_t k_sem = ipc_klucz(katalog, 'S');
    key_t k_kasa = ipc_klucz(katalog, 'K');
    key_t k_zlec = ipc_klucz(katalog, 'L');
    if (k_shm == -1 || k_sem == -1 || k_kasa == -1 || k_zlec == -1) return 1;

    shm_t *shm = shm_dolacz(k_shm);
    if (shm == NULL) return 1;
    int semid = sem_dolacz(k_sem);
    int kol_kasa = msg_dolacz(k_kasa);
    int kol_zlec = msg_dolacz(k_zlec);
    if (semid == -1 || kol_kasa == -1 || kol_zlec == -1) return 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = obsluga_sigterm;
    SPRAWDZ(sigaction(SIGTERM, &sa, NULL), "sigaction SIGTERM");
    sa.sa_handler = obsluga_sigusr1;
    SPRAWDZ(sigaction(SIGUSR1, &sa, NULL), "sigaction SIGUSR1");
    sa.sa_handler = obsluga_budzik;
    SPRAWDZ(sigaction(SIGALRM, &sa, NULL), "sigaction SIGALRM");
    sa.sa_handler = SIG_IGN;
    SPRAWDZ(sigaction(SIGINT, &sa, NULL), "sigaction SIGINT");
    SPRAWDZ(sigaction(SIGUSR2, &sa, NULL), "sigaction SIGUSR2");

    log_msg("start kasy, stawka %d zl za jednostke", CENA_PAKIETU);

    long poprzedni[MAX_W] = {0};
    long termin[MAX_W] = {0};
    int zlecono_odl[MAX_W] = {0};
    int nr_okresu = 0;

    while (!g_stop) {
        rachunek_t wplata;
        while (msg_odbierz(kol_kasa, &wplata, RACH_ROZMIAR, MTYP_WPLATA, IPC_NOWAIT) > 0) {
            przyjmij_wplate(&siec, shm, semid, kol_zlec, &wplata, termin, zlecono_odl);
        }

        if (g_rozlicz) {
            g_rozlicz = 0;
            nr_okresu++;
            wystaw_rachunki(&siec, shm, semid, kol_kasa, nr_okresu,
                            poprzedni, termin, zlecono_odl);
        }

        // kontrola terminow platnosci i wysylanie zlecen odlaczenia dluznikow
        long teraz = czas_ms();
        long najblizszy = 0;
        for (int i = 0; i < siec.n_w; i++) {
            if (termin[i] == 0) continue;
            if (teraz >= termin[i]) {
                termin[i] = 0;
                sem_lock(semid, SEM_MUTEX);
                int dlug = shm->m[i].naleznosc;
                sem_unlock(semid, SEM_MUTEX);

                if (dlug > 0 && !zlecono_odl[i]) {
                    zlecono_odl[i] = 1;
                    zlecenie_t zl = { PRIO_WINDYKACJA, ZLEC_ODLACZ, i };
                    if (msg_wyslij(kol_zlec, &zl, ZLEC_ROZMIAR, IPC_NOWAIT) == 0) {
                        log_msg("brak wplaty w terminie od %s (id %d, dlug %d zl) - zlecenie odlaczenia",
                                siec.w[i].nazwa, i, dlug);
                    }
                }
            } else if (najblizszy == 0 || termin[i] < najblizszy) {
                najblizszy = termin[i];
            }
        }

        if (najblizszy > 0) {
            long za_ile = najblizszy - teraz;
            if (za_ile < 1) za_ile = 1;
            ustaw_budzik_ms(za_ile);
        } else {
            ustaw_budzik_ms(0);
        }

        if (g_stop) break;
        if (g_rozlicz) continue;

        g_budzik = 0;
        ssize_t n = msg_odbierz(kol_kasa, &wplata, RACH_ROZMIAR, MTYP_WPLATA, 0);
        if (n > 0) {
            przyjmij_wplate(&siec, shm, semid, kol_zlec, &wplata, termin, zlecono_odl);
        }
    }

    ustaw_budzik_ms(0);
    log_msg("koniec pracy kasy, rozliczonych okresow: %d", nr_okresu);
    shm_odlacz(shm);
    log_close();
    return 0;
}
