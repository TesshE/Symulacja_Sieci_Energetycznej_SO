#include "wezel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include "ipc.h"
#include "komunikaty.h"
#include "log.h"

volatile sig_atomic_t g_koniec = 0;
volatile sig_atomic_t g_odczyt = 0;
volatile sig_atomic_t g_pogoda = 0;

// procedury obslugi sygnalow ustawiaja wylacznie flagi atomowe
static void obsluga_sigterm(int sig) {
    (void)sig;
    g_koniec = 1;
}

static void obsluga_sigusr1(int sig) {
    (void)sig;
    g_odczyt = 1;
}

static void obsluga_sigusr2(int sig) {
    (void)sig;
    g_pogoda = 1;
}

int wezel_start(int argc, char **argv, kontekst_t *k) {
    if (argc != 4) {
        fprintf(stderr, "uzycie: %s katalog id plik.conf\n", argv[0]);
        return -1;
    }

    snprintf(k->katalog, sizeof k->katalog, "%s", argv[1]);
    k->id = atoi(argv[2]);

    if (config_wczytaj(argv[3], &k->siec) == -1) return -1;
    if (k->id < 0 || k->id >= k->siec.n_w) {
        fprintf(stderr, "niepoprawne id wezla: %d\n", k->id);
        return -1;
    }

    wezel_cfg_t *w = &k->siec.w[k->id];
    k->typ = w->typ;
    k->param = w->param;
    k->p_awarii = w->p_awarii;
    k->pogoda_obs = 0;
    k->ostatni_stan = STAN_OK;
    k->zablokowane_loto = 0;
    k->seed = (unsigned)(czas_ms() ^ (getpid() << 8) ^ (k->id * 7919));
    snprintf(k->nazwa, sizeof k->nazwa, "%s", w->nazwa);

    // wyznaczenie list linii wchodzacych i wychodzacych dla danego wezla
    k->n_we = 0;
    k->n_wy = 0;
    for (int i = 0; i < k->siec.n_l; i++) {
        if (k->siec.l[i].cel == k->id) k->we[k->n_we++] = i;
        if (k->siec.l[i].zrodlo == k->id) k->wy[k->n_wy++] = i;
    }

    if (log_init(k->nazwa) == -1) return -1;

    key_t klucz_shm = ipc_klucz(k->katalog, 'M');
    key_t klucz_sem = ipc_klucz(k->katalog, 'S');
    key_t klucz_zgl = ipc_klucz(k->katalog, 'Z');
    key_t klucz_kasa = ipc_klucz(k->katalog, 'K');
    if (klucz_shm == -1 || klucz_sem == -1 || klucz_zgl == -1 || klucz_kasa == -1) return -1;

    k->shm = shm_dolacz(klucz_shm);
    if (k->shm == NULL) return -1;
    k->semid = sem_dolacz(klucz_sem);
    if (k->semid == -1) return -1;
    k->kol_zgl = msg_dolacz(klucz_zgl);
    if (k->kol_zgl == -1) return -1;
    k->kol_kasa = msg_dolacz(klucz_kasa);
    if (k->kol_kasa == -1) return -1;

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = obsluga_sigterm;
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction SIGTERM");
        return -1;
    }

    sa.sa_handler = obsluga_sigusr1;
    if (sigaction(SIGUSR1, &sa, NULL) == -1) {
        perror("sigaction SIGUSR1");
        return -1;
    }

    sa.sa_handler = obsluga_sigusr2;
    if (sigaction(SIGUSR2, &sa, NULL) == -1) {
        perror("sigaction SIGUSR2");
        return -1;
    }

    // wezly ignoruja SIGINT (Ctrl+C), zamknieciem zarzadza dyspozytor przez SIGTERM
    sa.sa_handler = SIG_IGN;
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction SIGINT");
        return -1;
    }
    return 0;
}

int wezel_otworz_linie(const kontekst_t *k, int linia, int flagi) {
    char sciezka[96];
    fifo_sciezka(k->katalog, linia, sciezka, sizeof sciezka);
    int fd = open(sciezka, flagi | O_CLOEXEC);
    if (fd == -1) perror("open linia");
    return fd;
}

long czas_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

int wezel_wyslij(kontekst_t *k, const int *fd, int *nastepny, const pakiet_t *p) {
    int n = k->n_wy;
    // proba wyslania pakietu kolejno na kazde wyjscie najwyzej jeden raz
    for (int proba = 0; proba < n; proba++) {
        int i = *nastepny;
        *nastepny = (*nastepny + 1) % n;
        int linia = k->wy[i];

        // jezeli semafor linii jest opuszczony (LOTO albo odciecie dluznika), pominiecie linii
        if (sem_trylock(k->semid, SEM_LINIA(linia)) == -1) {
            if (errno == EAGAIN) k->zablokowane_loto++;
            continue;
        }

        if (!k->shm->l[linia].zamknieta) {
            sem_unlock(k->semid, SEM_LINIA(linia));
            continue;
        }

        ssize_t w = write(fd[i], p, sizeof *p);
        int err = errno;
        sem_unlock(k->semid, SEM_LINIA(linia));

        if (w == (ssize_t)sizeof *p) return 0;
        if (w == -1 && err != EAGAIN && err != EINTR) {
            errno = err;
            perror("write do linii");
        }
    }
    return -1;
}

void wezel_czekaj_na_koniec(void) {
    // atomowe odblokowanie SIGTERM i uspienie w sigsuspend zapobiega zgubieniu sygnalu
    sigset_t blok, stara;
    sigemptyset(&blok);
    sigaddset(&blok, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &blok, &stara) == -1) {
        perror("sigprocmask");
        return;
    }

    while (!g_koniec) sigsuspend(&stara);

    if (sigprocmask(SIG_SETMASK, &stara, NULL) == -1) {
        perror("sigprocmask restore");
    }
}

void wezel_stop(kontekst_t *k) {
    shm_odlacz(k->shm);
    log_close();
}

int wezel_tick_awarii(kontekst_t *k) {
    // po SIGUSR2 wzrasta prawdopodobienstwo awarii elementow z wlaczona losowoscia
    if (g_pogoda && !k->pogoda_obs) {
        k->pogoda_obs = 1;
        if (k->p_awarii > 0 && k->p_awarii < 10000) {
            int stare = k->p_awarii;
            k->p_awarii *= 3;
            if (k->p_awarii > 5000) k->p_awarii = 5000;
            log_msg("SIGUSR2: wzrost prawdopodobienstwa awarii z %d do %d",
                    stare, k->p_awarii);
        }
    }

    sem_lock(k->semid, SEM_MUTEX);

    int stan = k->shm->w[k->id].stan;
    // ujemne p_awarii oznacza jednorazowa wymuszona usterke po zadanej liczbie tickow
    if (stan == STAN_OK && k->p_awarii < 0) {
        k->p_awarii++;
        if (k->p_awarii == 0) {
            k->shm->w[k->id].stan = STAN_AWARIA;
            stan = STAN_AWARIA;
        }
    } else if (stan == STAN_OK && k->p_awarii > 0 &&
               (int)(rand_r(&k->seed) % 10000) < k->p_awarii) {
        k->shm->w[k->id].stan = STAN_AWARIA;
        stan = STAN_AWARIA;
    }

    sem_unlock(k->semid, SEM_MUTEX);

    // zapis do logu wylacznie w momencie zmiany stanu wezla
    if (stan != k->ostatni_stan) {
        if (stan == STAN_AWARIA) log_msg("AWARIA, wstrzymanie dzialania");
        else if (stan == STAN_NAPRAWA) log_msg("rozpoczecie naprawy przez montera");
        else log_msg("koniec naprawy, wznowienie dzialania");
        k->ostatni_stan = stan;
    }
    return stan == STAN_OK;
}

void wezel_zglos(kontekst_t *k, int typ) {
    zgloszenie_t z;
    z.mtype = MTYP_ZGLOSZENIE;
    z.typ = typ;
    z.id_odbiorcy = k->id;
    z.czas_ms = czas_ms();

    // IPC_NOWAIT chroni odbiorce przed zawieszeniem przy przepelnionej kolejce
    if (msg_wyslij(k->kol_zgl, &z, ZGL_ROZMIAR, IPC_NOWAIT) == -1) {
        log_msg("blad wysylania zgloszenia do dyspozytora");
    }
}
