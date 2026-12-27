#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include "config.h"
#include "dane.h"
#include "ipc.h"
#include "komunikaty.h"
#include "lokalizacja.h"
#include "wezel.h"
#include "log.h"
#include "util.h"

// ile ms czekam na reszte zgloszen po kolejnym braku pradu
#define OKNO_ZGL_MS     350
#define MAX_OKNO_ZGL_MS 1000

// zasoby dyspozytora trzymane w zmiennych globalnych,
// bo funkcja sprzatajaca (atexit) nie dostaje zadnych argumentow
static siec_cfg_t g_siec;
static char       g_katalog[64];
static key_t      g_klucz_shm;
static int        g_shm_jest = 0;
static shm_t     *g_shm = NULL;
static int        g_semid = -1;
static int        g_kol_zgl = -1;
static int        g_fifo_fd[MAX_L];
static int        g_n_fifo = 0;        // ile FIFO juz utworzylem
static int        g_katalog_jest = 0;
static pid_t      g_pid[MAX_W];        // pidy uruchomionych wezlow
static int        g_n_pid = 0;

// SIGINT (Ctrl+C) i SIGTERM ustawiaja g_stop, a SIGALRM budzi petle z msgrcv
static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_budzik = 0;
static sigset_t g_stara_maska;         // maska sygnalow sprzed blokowania

static void obsluga_stop(int sig) {
    (void)sig;
    g_stop = 1;
    alarm(1);   // gdyby sygnal przyszedl tuz przed wejsciem w msgrcv
}

static void obsluga_budzik(int sig) {
    (void)sig;
    g_budzik = 1;
}

// ustawia obsluge sygnalow i blokuje je na czas tworzenia zasobow i forkow
static void ustaw_sygnaly(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = obsluga_stop;
    SPRAWDZ(sigaction(SIGINT, &sa, NULL), "sigaction SIGINT");
    SPRAWDZ(sigaction(SIGTERM, &sa, NULL), "sigaction SIGTERM");

    sa.sa_handler = obsluga_budzik;
    SPRAWDZ(sigaction(SIGALRM, &sa, NULL), "sigaction SIGALRM");

    sigset_t blok;
    sigemptyset(&blok);
    sigaddset(&blok, SIGINT);
    sigaddset(&blok, SIGTERM);
    sigaddset(&blok, SIGALRM);
    SPRAWDZ(sigprocmask(SIG_BLOCK, &blok, &g_stara_maska), "sigprocmask");
}

// ustawia budzik SIGALRM za podana liczbe ms (0 = wylacz)
static void ustaw_budzik_ms(long ms) {
    struct itimerval it;
    memset(&it, 0, sizeof it);
    if (ms > 0) {
        it.it_value.tv_sec = ms / 1000;
        it.it_value.tv_usec = (ms % 1000) * 1000;
        // powtarzam co 50 ms, gdyby budzik zadzwonil tuz przed msgrcv
        it.it_interval.tv_sec = 0;
        it.it_interval.tv_usec = 50000;
    }
    SPRAWDZ(setitimer(ITIMER_REAL, &it, NULL), "setitimer");
}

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
    ustaw_budzik_ms(0);

    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] > 0) kill(g_pid[i], SIGTERM);
    }
    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] <= 0) continue;

        int status;
        while (waitpid(g_pid[i], &status, 0) == -1) {
            if (errno == EINTR) continue;
            perror("waitpid");
            status = 0;
            break;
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
    if (g_kol_zgl != -1) {
        msg_usun(g_kol_zgl);
        g_kol_zgl = -1;
    }
    if (g_katalog_jest) {
        rmdir(g_katalog);
        g_katalog_jest = 0;
    }
    log_msg("posprzatane");
    log_close();
}

// tworzy katalog, FIFO dla kazdej linii, pamiec dzielona, semafory i kolejke zgloszen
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
    key_t klucz_zgl = ipc_klucz(g_katalog, 'Z');
    SPRAWDZ(klucz_zgl, "ipc_klucz Z");

    g_shm = shm_utworz(g_klucz_shm);
    SPRAWDZ_PTR(g_shm, "shm_utworz");
    g_shm_jest = 1;

    // 1 mutex + po jednym semaforze na linie
    g_semid = sem_utworz(klucz_sem, 1 + g_siec.n_l);
    SPRAWDZ(g_semid, "sem_utworz");

    g_kol_zgl = msg_utworz(klucz_zgl);
    SPRAWDZ(g_kol_zgl, "msg_utworz zgl");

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
            // maska sygnalow zostaje po exec, wiec odblokowuje je, zeby wezel dostal SIGTERM
            sigprocmask(SIG_SETMASK, &g_stara_maska, NULL);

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

// aktualizuje maske odbiorcow bez pradu po odebraniu jednego zgloszenia
static void obsluz_zgloszenie(const zgloszenie_t *z, uint64_t *brak_maska,
                              uint64_t *aktywne_awarie, long *pierwsze_ms,
                              long *termin_lok_ms) {
    int id = z->id_odbiorcy;
    if (id < 0 || id >= g_siec.n_w) return;
    uint64_t bit = 1ULL << id;

    if (z->typ == ZGL_BRAK) {
        if (*brak_maska & bit) return;
        *brak_maska |= bit;
        log_msg("zgloszenie: brak zasilania u %s (id %d)", g_siec.w[id].nazwa, id);

        long teraz = czas_ms();
        if (*termin_lok_ms == 0) {
            *pierwsze_ms = teraz;
            *termin_lok_ms = teraz + OKNO_ZGL_MS;
        } else {
            // przesuwam koniec okna, ale nie dalej niz MAX_OKNO_ZGL_MS od pierwszego zgloszenia
            long nowy = teraz + OKNO_ZGL_MS;
            long limit = *pierwsze_ms + MAX_OKNO_ZGL_MS;
            if (nowy > limit) nowy = limit;
            if (nowy > *termin_lok_ms) *termin_lok_ms = nowy;
        }
    } else if (z->typ == ZGL_POWROT) {
        if (!(*brak_maska & bit)) return;
        *brak_maska &= ~bit;
        log_msg("zgloszenie: powrot zasilania u %s (id %d)", g_siec.w[id].nazwa, id);

        // jak odbiorca za jakims wezlem odzyskal prad, to ten wezel juz nie odcina zasilania
        for (int w = 0; w < g_siec.n_w; w++) {
            if (!(*aktywne_awarie & (1ULL << w))) continue;
            if (lokalizacja_odbiorcy_za(&g_siec, w) & bit) {
                *aktywne_awarie &= ~(1ULL << w);
            }
        }
    }
}

// szuka uszkodzonego wezla na podstawie zebranych zgloszen
static void uruchom_lokalizacje(uint64_t brak_maska, uint64_t *aktywne_awarie) {
    if (brak_maska == 0) return;

    int stan[MAX_W];
    sem_lock(g_semid, SEM_MUTEX);
    for (int i = 0; i < g_siec.n_w; i++) {
        stan[i] = g_shm->w[i].stan;
    }
    sem_unlock(g_semid, SEM_MUTEX);

    int wynik[MAX_W];
    int ile = lokalizuj(&g_siec, brak_maska, stan, wynik);
    for (int i = 0; i < ile; i++) {
        int id = wynik[i];
        uint64_t bit = 1ULL << id;
        if (*aktywne_awarie & bit) continue;
        *aktywne_awarie |= bit;
        log_msg("lokalizacja: awaria wezla %d (%s, %s)",
                id, g_siec.w[id].nazwa, typ_nazwa(g_siec.w[id].typ));
    }
}

int main(int argc, char **argv) {
    const char *plik_conf = (argc > 1) ? argv[1] : "config/siec_mala.conf";
    int czas_s = (argc > 2) ? atoi(argv[2]) : 3;   // 0 = bez limitu, do Ctrl+C

    if (log_init("dyspozytor") == -1) return 1;
    if (config_wczytaj(plik_conf, &g_siec) == -1) return 1;

    // atexit wywoluje funkcje od ostatniej zarejestrowanej: najpierw zabijam wezly, potem sprzatam
    atexit(sprzatnij);
    atexit(zakoncz_wezly);

    ustaw_sygnaly();
    utworz_zasoby();
    uruchom_wezly(plik_conf);

    long koniec_ms = 0;
    if (czas_s > 0) {
        log_msg("symulacja dziala %d s (albo do Ctrl+C)", czas_s);
        koniec_ms = czas_ms() + czas_s * 1000L;
    } else {
        log_msg("symulacja dziala do Ctrl+C");
    }

    // odblokowuje sygnaly, zeby przerywaly blokujacy msgrcv
    SPRAWDZ(sigprocmask(SIG_SETMASK, &g_stara_maska, NULL), "sigprocmask odblokuj");

    uint64_t brak_maska = 0;
    uint64_t aktywne_awarie = 0;
    long pierwsze_ms = 0;
    long termin_lok_ms = 0;

    while (!g_stop) {
        // wyjmuje wszystkie zgloszenia, ktore juz leza w kolejce
        zgloszenie_t z;
        while (msg_odbierz(g_kol_zgl, &z, ZGL_ROZMIAR, 0, IPC_NOWAIT) > 0) {
            obsluz_zgloszenie(&z, &brak_maska, &aktywne_awarie, &pierwsze_ms, &termin_lok_ms);
        }

        long teraz = czas_ms();
        if (koniec_ms > 0 && teraz >= koniec_ms) break;

        if (termin_lok_ms > 0 && teraz >= termin_lok_ms) {
            termin_lok_ms = 0;
            pierwsze_ms = 0;
            uruchom_lokalizacje(brak_maska, &aktywne_awarie);
        }

        // wyznaczam kiedy najblizej trzeba obudzic dyspozytora
        long najblizszy = 0;
        if (koniec_ms > 0) najblizszy = koniec_ms;
        if (termin_lok_ms > 0 && (najblizszy == 0 || termin_lok_ms < najblizszy)) {
            najblizszy = termin_lok_ms;
        }

        if (najblizszy > 0) {
            long za_ile = najblizszy - teraz;
            if (za_ile < 1) za_ile = 1;
            ustaw_budzik_ms(za_ile);
        } else {
            ustaw_budzik_ms(0);
        }

        if (g_stop) break;

        // blokujace czekanie na kolejne zgloszenie albo budzik/Ctrl+C (brak aktywnego czekania)
        g_budzik = 0;
        ssize_t n = msg_odbierz(g_kol_zgl, &z, ZGL_ROZMIAR, 0, 0);
        if (n > 0) {
            obsluz_zgloszenie(&z, &brak_maska, &aktywne_awarie, &pierwsze_ms, &termin_lok_ms);
        }
    }

    ustaw_budzik_ms(0);
    log_msg("koniec symulacji, zamykam wezly");
    // zakoncz_wezly i sprzatnij wykonaja sie same przy wyjsciu z main
    return 0;
}
