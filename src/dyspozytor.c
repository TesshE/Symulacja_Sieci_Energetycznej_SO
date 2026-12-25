#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "config.h"
#include "dane.h"
#include "ipc.h"
#include "log.h"
#include "util.h"

// zasoby dyspozytora trzymam w zmiennych globalnych,
// bo funkcja sprzatajaca (atexit) nie dostaje zadnych argumentow
static siec_cfg_t g_siec;
static char       g_katalog[64];
static key_t      g_klucz_shm;
static int        g_shm_jest = 0;
static shm_t     *g_shm = NULL;
static int        g_semid = -1;
static int        g_fifo_fd[MAX_L];
static int        g_n_fifo = 0;        // ile FIFO juz utworzylem
static int        g_katalog_jest = 0;
static pid_t      g_pid[MAX_W];        // pidy uruchomionych wezlow
static int        g_n_pid = 0;

// nazwa programu dla danego typu wezla
static const char *program_dla_typu(int typ) {
    switch (typ) {
        case TYP_ELEKTROWNIA: return "bin/elektrownia";
        case TYP_OZE:         return "bin/oze";
        case TYP_GPZ:
        case TYP_TRAFO:       return "bin/stacja";
        case TYP_ODBIORCA:    return "bin/odbiorca";
        case TYP_GMINA:       return "bin/gmina";
    }
    return NULL;
}

// wysyla SIGTERM wszystkim wezlom i czeka az sie skoncza
static void zakoncz_wezly(void) {
    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] > 0) kill(g_pid[i], SIGTERM);
    }
    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] <= 0) continue;

        int status;
        if (waitpid(g_pid[i], &status, 0) == -1) {
            perror("waitpid");
            continue;
        }
        if (WIFEXITED(status)) {
            log_msg("wezel %d (pid %d) skonczyl z kodem %d", i, g_pid[i], WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            log_msg("wezel %d (pid %d) zabity sygnalem %d", i, g_pid[i], WTERMSIG(status));
        }
        g_pid[i] = 0;
    }
}

// usuwa wszystko co dyspozytor utworzyl, mozna ja wywolac w dowolnym momencie
static void sprzatnij(void) {
    char sciezka[96];

    for (int i = 0; i < g_n_fifo; i++) {
        close(g_fifo_fd[i]);
        fifo_sciezka(g_katalog, i, sciezka, sizeof sciezka);
        unlink(sciezka);
    }
    g_n_fifo = 0;

    if (g_shm != NULL) {
        shm_odlacz(g_shm);
        g_shm = NULL;
    }
    if (g_shm_jest) {
        shm_usun(g_klucz_shm);
        g_shm_jest = 0;
    }
    if (g_semid != -1) {
        sem_usun(g_semid);
        g_semid = -1;
    }
    if (g_katalog_jest) {
        rmdir(g_katalog);
        g_katalog_jest = 0;
    }
    log_msg("posprzatane");
    log_close();
}

// tworzy katalog, FIFO dla kazdej linii, pamiec dzielona i semafory
static void utworz_zasoby(void) {
    snprintf(g_katalog, sizeof g_katalog, "/tmp/energia_%d", getpid());
    SPRAWDZ(mkdir(g_katalog, 0700), "mkdir katalog");
    g_katalog_jest = 1;

    // FIFO trzymam otwarte do czytania i pisania (O_RDWR) przez caly czas.
    // Dzieki temu wezly, ktore otwieraja je pozniej, nigdy nie dostana ENXIO.
    // O_CLOEXEC: po exec wezly nie dziedzicza tych deskryptorow.
    for (int i = 0; i < g_siec.n_l; i++) {
        char sciezka[96];
        fifo_sciezka(g_katalog, i, sciezka, sizeof sciezka);
        SPRAWDZ(mkfifo(sciezka, 0600), "mkfifo");
        int fd = open(sciezka, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd == -1) {
            unlink(sciezka);
            perror("open fifo");
            exit(EXIT_FAILURE);
        }
        g_fifo_fd[i] = fd;
        g_n_fifo++;
    }

    g_klucz_shm = ipc_klucz(g_katalog, 'M');
    SPRAWDZ(g_klucz_shm, "ipc_klucz M");
    key_t klucz_sem = ipc_klucz(g_katalog, 'S');
    SPRAWDZ(klucz_sem, "ipc_klucz S");

    g_shm = shm_utworz(g_klucz_shm);
    SPRAWDZ_PTR(g_shm, "shm_utworz");
    g_shm_jest = 1;

    // 1 mutex + po jednym semaforze na linie
    g_semid = sem_utworz(klucz_sem, 1 + g_siec.n_l);
    SPRAWDZ(g_semid, "sem_utworz");

    // przepisuje siec z configu do pamieci dzielonej
    g_shm->n_w = g_siec.n_w;
    g_shm->n_l = g_siec.n_l;
    for (int i = 0; i < g_siec.n_w; i++) {
        g_shm->w[i].typ = g_siec.w[i].typ;
        g_shm->w[i].stan = STAN_OK;
    }
    for (int i = 0; i < g_siec.n_l; i++) {
        g_shm->l[i].zrodlo = g_siec.l[i].zrodlo;
        g_shm->l[i].cel = g_siec.l[i].cel;
        g_shm->l[i].zamknieta = 1;
    }
    log_msg("zasoby gotowe, katalog %s", g_katalog);
}

// robi fork + exec dla kazdego wezla z configu
static void uruchom_wezly(const char *plik_conf) {
    for (int i = 0; i < g_siec.n_w; i++) {
        const char *prog = program_dla_typu(g_siec.w[i].typ);
        if (prog == NULL) {
            fprintf(stderr, "brak programu dla wezla %d\n", i);
            exit(EXIT_FAILURE);
        }

        pid_t pid = fork();
        if (pid == -1) {
            perror("fork");
            exit(EXIT_FAILURE);   // atexit zabije juz uruchomione i posprzata
        }

        if (pid == 0) {
            char id[16];
            snprintf(id, sizeof id, "%d", i);
            execl(prog, prog, g_katalog, id, plik_conf, (char *)NULL);
            // jak exec sie udal, tu juz nie wracamy
            perror("execl");
            _exit(127);   // _exit, zeby dziecko nie uruchomilo sprzatania dyspozytora
        }

        g_pid[i] = pid;
        g_n_pid++;

        sem_lock(g_semid, SEM_MUTEX);
        g_shm->w[i].pid = pid;
        sem_unlock(g_semid, SEM_MUTEX);

        log_msg("uruchomilem wezel %d (%s), pid %d", i, g_siec.w[i].nazwa, pid);
    }
}

int main(int argc, char **argv) {
    const char *plik_conf = (argc > 1) ? argv[1] : "config/siec_mala.conf";
    int czas_s = (argc > 2) ? atoi(argv[2]) : 3;

    if (log_init("dyspozytor") == -1) return 1;
    if (config_wczytaj(plik_conf, &g_siec) == -1) return 1;

    // atexit wywoluje funkcje od ostatniej zarejestrowanej: najpierw zabijam wezly, potem sprzatam
    atexit(sprzatnij);
    atexit(zakoncz_wezly);

    utworz_zasoby();
    uruchom_wezly(plik_conf);

    log_msg("symulacja dziala %d s", czas_s);
    struct timespec ts = { czas_s, 0 };
    nanosleep(&ts, NULL);

    // zakoncz_wezly i sprzatnij wykonaja sie same przy wyjsciu z main
    return 0;
}
