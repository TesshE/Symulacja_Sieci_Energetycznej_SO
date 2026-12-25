#include "wezel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ipc.h"
#include "log.h"

volatile sig_atomic_t g_koniec = 0;

// handler tylko ustawia flage, wiecej nic nie wolno
static void obsluga_sigterm(int sig) {
    (void)sig;
    g_koniec = 1;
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
        fprintf(stderr, "zle id wezla: %d\n", k->id);
        return -1;
    }

    wezel_cfg_t *w = &k->siec.w[k->id];
    k->typ = w->typ;
    k->param = w->param;
    snprintf(k->nazwa, sizeof k->nazwa, "%s", w->nazwa);

    if (log_init(k->nazwa) == -1) return -1;

    key_t klucz_shm = ipc_klucz(k->katalog, 'M');
    key_t klucz_sem = ipc_klucz(k->katalog, 'S');
    if (klucz_shm == -1 || klucz_sem == -1) return -1;

    k->shm = shm_dolacz(klucz_shm);
    if (k->shm == NULL) return -1;
    k->semid = sem_dolacz(klucz_sem);
    if (k->semid == -1) return -1;

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = obsluga_sigterm;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction");
        return -1;
    }
    return 0;
}

void wezel_czekaj_na_koniec(void) {
    // blokuje SIGTERM, a sigsuspend odblokowuje go dopiero w czasie spania
    // dzieki temu sygnal nie moze przyjsc "pomiedzy" sprawdzeniem flagi a spaniem
    sigset_t blok, stara;
    sigemptyset(&blok);
    sigaddset(&blok, SIGTERM);
    sigprocmask(SIG_BLOCK, &blok, &stara);

    while (!g_koniec) sigsuspend(&stara);

    sigprocmask(SIG_SETMASK, &stara, NULL);
}

void wezel_stop(kontekst_t *k) {
    shm_odlacz(k->shm);
    log_close();
}
