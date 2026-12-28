#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "config.h"
#include "dane.h"
#include "ipc.h"
#include "komunikaty.h"
#include "log.h"

static volatile sig_atomic_t g_koniec = 0;
static volatile sig_atomic_t g_rozlicz = 0;

static void obsluga_sigterm(int sig) {
    (void)sig;
    g_koniec = 1;
}

static void obsluga_sigusr1(int sig) {
    (void)sig;
    g_rozlicz = 1;
}

static int czy_klient(int typ) {
    return typ == TYP_ODBIORCA || typ == TYP_GMINA;
}

// odczytuje liczniki z pamieci dzielonej i wysyla rachunki do odbiorcow
static void wystaw_rachunki(const siec_cfg_t *siec, shm_t *shm, int semid,
                            int kol_kasa, int nr_okresu, long *poprzedni) {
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
        } else {
            log_msg("okres %d: nie udalo sie wyslac rachunku dla %s", nr_okresu, siec->w[i].nazwa);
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
    (void)kol_zlec;   // zlecenia odlaczenia dluznikow dojda w kroku 27

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = obsluga_sigterm;
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction SIGTERM");
        return 1;
    }
    sa.sa_handler = obsluga_sigusr1;
    if (sigaction(SIGUSR1, &sa, NULL) == -1) {
        perror("sigaction SIGUSR1");
        return 1;
    }
    sa.sa_handler = SIG_IGN;
    sigaction(SIGINT, &sa, NULL);

    // blokuje SIGTERM i SIGUSR1 poza sigsuspend, zeby zaden sygnal nie uciekl
    sigset_t blok, stara;
    sigemptyset(&blok);
    sigaddset(&blok, SIGTERM);
    sigaddset(&blok, SIGUSR1);
    sigprocmask(SIG_BLOCK, &blok, &stara);

    log_msg("start kasy, stawka %d zl za jednostke", CENA_PAKIETU);

    long poprzedni[MAX_W] = {0};
    int nr_okresu = 0;

    while (!g_koniec) {
        if (!g_rozlicz) {
            sigsuspend(&stara);
        }
        if (g_rozlicz) {
            g_rozlicz = 0;
            nr_okresu++;
            wystaw_rachunki(&siec, shm, semid, kol_kasa, nr_okresu, poprzedni);
        }
    }

    sigprocmask(SIG_SETMASK, &stara, NULL);
    log_msg("koniec pracy kasy, rozliczonych okresow: %d", nr_okresu);
    shm_odlacz(shm);
    log_close();
    return 0;
}
