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

// czas zbierania zgloszen w oknie korelacji przed wyznaczeniem uszkodzonego wezla
#define OKNO_ZGL_MS     350
#define MAX_OKNO_ZGL_MS 1000

// zasoby dyspozytora w zmiennych statycznych na potrzeby funkcji sprzatajacej z atexit
static siec_cfg_t g_siec;
static char       g_katalog[64];
static key_t      g_klucz_shm;
static int        g_shm_jest = 0;
static shm_t     *g_shm = NULL;
static int        g_semid = -1;
static int        g_kol_zgl = -1;
static int        g_kol_zlec = -1;
static int        g_kol_kasa = -1;
static int        g_fifo_fd[MAX_L];
static int        g_n_fifo = 0;
static int        g_katalog_jest = 0;
static pid_t      g_pid[MAX_W];
static int        g_n_pid = 0;
static pid_t      g_pid_monter[MAX_M];
static int        g_n_monter = 0;
static pid_t      g_pid_kasa = 0;

// flagi ustawiane w procedurach obslugi sygnalow
static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_budzik = 0;
static volatile sig_atomic_t g_rozlicz = 0;
static volatile sig_atomic_t g_zalamanie = 0;
static sigset_t g_stara_maska;

static void obsluga_stop(int sig) {
    (void)sig;
    g_stop = 1;
    alarm(1);   // zabezpieczenie na wypadek nadejscia sygnalu tuz przed msgrcv
}

static void obsluga_budzik(int sig) {
    (void)sig;
    g_budzik = 1;
}

static void obsluga_rozlicz(int sig) {
    (void)sig;
    g_rozlicz = 1;
}

static void obsluga_zalamanie(int sig) {
    (void)sig;
    g_zalamanie = 1;
}

// rejestracja procedur obslugi sygnalow i ich zablokowanie na czas inicjalizacji
static void ustaw_sygnaly(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = obsluga_stop;
    SPRAWDZ(sigaction(SIGINT, &sa, NULL), "sigaction SIGINT");
    SPRAWDZ(sigaction(SIGTERM, &sa, NULL), "sigaction SIGTERM");

    sa.sa_handler = obsluga_budzik;
    SPRAWDZ(sigaction(SIGALRM, &sa, NULL), "sigaction SIGALRM");

    sa.sa_handler = obsluga_rozlicz;
    SPRAWDZ(sigaction(SIGUSR1, &sa, NULL), "sigaction SIGUSR1");

    sa.sa_handler = obsluga_zalamanie;
    SPRAWDZ(sigaction(SIGUSR2, &sa, NULL), "sigaction SIGUSR2");

    sigset_t blok;
    sigemptyset(&blok);
    sigaddset(&blok, SIGINT);
    sigaddset(&blok, SIGTERM);
    sigaddset(&blok, SIGALRM);
    sigaddset(&blok, SIGUSR1);
    sigaddset(&blok, SIGUSR2);
    SPRAWDZ(sigprocmask(SIG_BLOCK, &blok, &g_stara_maska), "sigprocmask");
}

// uzbrojenie budzika SIGALRM na zadana liczbe ms (0 wylacza budzik)
static void ustaw_budzik_ms(long ms) {
    struct itimerval it;
    memset(&it, 0, sizeof it);
    if (ms > 0) {
        it.it_value.tv_sec = ms / 1000;
        it.it_value.tv_usec = (ms % 1000) * 1000;
        // krotki interwal powtarzania na wypadek wyscigu tuz przed wywolaniem msgrcv
        it.it_interval.tv_sec = 0;
        it.it_interval.tv_usec = 50000;
    }
    SPRAWDZ(setitimer(ITIMER_REAL, &it, NULL), "setitimer");
}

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

static void czekaj_na_proces(pid_t pid, const char *rola, int nr) {
    int status = 0;
    while (waitpid(pid, &status, 0) == -1) {
        if (errno == EINTR) continue;
        perror("waitpid");
        return;
    }
    if (WIFEXITED(status)) {
        log_msg("%s %d (pid %d) zakonczony z kodem %d", rola, nr, pid, WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        log_msg("%s %d (pid %d) zakonczony sygnalem %d", rola, nr, pid, WTERMSIG(status));
    }
}

// wyslanie SIGTERM do wszystkich procesow potomnych i odebranie ich statusow
static void zakoncz_procesy(void) {
    ustaw_budzik_ms(0);

    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] > 0) kill(g_pid[i], SIGTERM);
    }
    for (int i = 0; i < g_n_monter; i++) {
        if (g_pid_monter[i] > 0) kill(g_pid_monter[i], SIGTERM);
    }
    if (g_pid_kasa > 0) kill(g_pid_kasa, SIGTERM);

    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] <= 0) continue;
        czekaj_na_proces(g_pid[i], "wezel", i);
        g_pid[i] = 0;
    }
    for (int i = 0; i < g_n_monter; i++) {
        if (g_pid_monter[i] <= 0) continue;
        czekaj_na_proces(g_pid_monter[i], "monter", i);
        g_pid_monter[i] = 0;
    }
    if (g_pid_kasa > 0) {
        czekaj_na_proces(g_pid_kasa, "kasa", 0);
        g_pid_kasa = 0;
    }
}

// usuniecie wszystkich utworzonych zasobow IPC oraz plikow FIFO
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
    if (g_kol_zlec != -1) {
        msg_usun(g_kol_zlec);
        g_kol_zlec = -1;
    }
    if (g_kol_kasa != -1) {
        msg_usun(g_kol_kasa);
        g_kol_kasa = -1;
    }
    if (g_katalog_jest) {
        rmdir(g_katalog);
        g_katalog_jest = 0;
    }
    log_msg("zasoby systemowe posprzatane");
    log_close();
}

// utworzenie katalogu roboczego, plikow FIFO, pamieci dzielonej, semaforow i kolejek
static void utworz_zasoby(void) {
    snprintf(g_katalog, sizeof g_katalog, "/tmp/energia_%d", getpid());
    SPRAWDZ(mkdir(g_katalog, 0700), "mkdir katalog");
    g_katalog_jest = 1;

    // dyspozytor utrzymuje kazde FIFO otwarte w trybie O_RDWR przez cala symulacje,
    // co zapobiega bledom ENXIO przy otwieraniu linii w dowolnej kolejnosci przez wezly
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
    key_t klucz_zlec = ipc_klucz(g_katalog, 'L');
    SPRAWDZ(klucz_zlec, "ipc_klucz L");
    key_t klucz_kasa = ipc_klucz(g_katalog, 'K');
    SPRAWDZ(klucz_kasa, "ipc_klucz K");

    g_shm = shm_utworz(g_klucz_shm);
    SPRAWDZ_PTR(g_shm, "shm_utworz");
    g_shm_jest = 1;

    // semafor 0 to mutex pamieci dzielonej, semafory 1..n_l to blokady linii
    g_semid = sem_utworz(klucz_sem, 1 + g_siec.n_l);
    SPRAWDZ(g_semid, "sem_utworz");

    g_kol_zgl = msg_utworz(klucz_zgl);
    SPRAWDZ(g_kol_zgl, "msg_utworz zgl");
    g_kol_zlec = msg_utworz(klucz_zlec);
    SPRAWDZ(g_kol_zlec, "msg_utworz zlec");
    g_kol_kasa = msg_utworz(klucz_kasa);
    SPRAWDZ(g_kol_kasa, "msg_utworz kasa");

    // inicjalizacja topologii i poczatkowego stanu lacznikow w pamieci dzielonej
    g_shm->n_w = g_siec.n_w;
    g_shm->n_l = g_siec.n_l;
    for (int i = 0; i < g_siec.n_w; i++) {
        g_shm->w[i].typ = g_siec.w[i].typ;
        g_shm->w[i].stan = STAN_OK;
    }
    for (int i = 0; i < g_siec.n_l; i++) {
        g_shm->l[i].zrodlo = g_siec.l[i].zrodlo;
        g_shm->l[i].cel = g_siec.l[i].cel;
        g_shm->l[i].zamknieta = g_siec.l[i].otwarta ? 0 : 1;
    }
    log_msg("zasoby gotowe, katalog %s", g_katalog);
}

// uruchomienie procesow wezlow, brygad monterskich oraz kasy przez fork + exec
static void uruchom_procesy(const char *plik_conf) {
    for (int i = 0; i < g_siec.n_w; i++) {
        const char *prog = program_dla_typu(g_siec.w[i].typ);
        if (prog == NULL) {
            fprintf(stderr, "brak programu dla wezla %d\n", i);
            exit(EXIT_FAILURE);
        }

        pid_t pid = fork();
        SPRAWDZ(pid, "fork wezel");

        if (pid == 0) {
            sigprocmask(SIG_SETMASK, &g_stara_maska, NULL);
            char id[16];
            snprintf(id, sizeof id, "%d", i);
            execl(prog, prog, g_katalog, id, plik_conf, (char *)NULL);
            perror("execl wezel");
            _exit(127);
        }

        g_pid[i] = pid;
        g_n_pid++;

        sem_lock(g_semid, SEM_MUTEX);
        g_shm->w[i].pid = pid;
        sem_unlock(g_semid, SEM_MUTEX);

        log_msg("uruchomiono wezel %d (%s), pid %d", i, g_siec.w[i].nazwa, pid);
    }

    for (int m = 0; m < g_siec.n_m; m++) {
        pid_t pid = fork();
        SPRAWDZ(pid, "fork monter");

        if (pid == 0) {
            sigprocmask(SIG_SETMASK, &g_stara_maska, NULL);
            char nr[16];
            snprintf(nr, sizeof nr, "%d", m);
            execl("bin/monter", "bin/monter", g_katalog, nr, plik_conf, (char *)NULL);
            perror("execl monter");
            _exit(127);
        }

        g_pid_monter[m] = pid;
        g_n_monter++;
        log_msg("uruchomiono montera %d, pid %d", m, pid);
    }

    pid_t pid = fork();
    SPRAWDZ(pid, "fork kasa");
    if (pid == 0) {
        sigprocmask(SIG_SETMASK, &g_stara_maska, NULL);
        execl("bin/kasa", "bin/kasa", g_katalog, plik_conf, (char *)NULL);
        perror("execl kasa");
        _exit(127);
    }
    g_pid_kasa = pid;
    log_msg("uruchomiono kase, pid %d", pid);
}

// wyznaczenie priorytetu naprawy wg poziomu napiecia (1 = NN najwyzszy .. 4 = nn)
static int priorytet_wezla(const siec_cfg_t *siec, int id) {
    switch (siec->w[id].typ) {
        case TYP_ELEKTROWNIA: return POZ_NN;
        case TYP_GPZ:         return POZ_WN;
        case TYP_OZE:
        case TYP_TRAFO:       return POZ_SN;
        default:              break;
    }
    for (int i = 0; i < siec->n_l; i++) {
        if (siec->l[i].cel == id) return siec->l[i].poziom;
    }
    return POZ_NISKIE;
}

// wyznaczenie maski sprawnych wezlow zasilanych aktualnie ze zrodel po zamknietych liniach
static uint64_t wezly_zasilane(const int *stan, const int *zamk, int pomijany) {
    uint64_t zasilane = 0;
    int stos[MAX_W];
    int sp = 0;

    for (int i = 0; i < g_siec.n_w; i++) {
        int t = g_siec.w[i].typ;
        if (i == pomijany || stan[i] != STAN_OK) continue;
        if (t == TYP_ELEKTROWNIA || t == TYP_OZE) {
            zasilane |= 1ULL << i;
            stos[sp++] = i;
        }
    }

    while (sp > 0) {
        int a = stos[--sp];
        for (int i = 0; i < g_siec.n_l; i++) {
            if (!zamk[i] || g_siec.l[i].zrodlo != a) continue;
            int b = g_siec.l[i].cel;
            if (b == pomijany || stan[b] != STAN_OK) continue;
            if (zasilane & (1ULL << b)) continue;
            zasilane |= 1ULL << b;
            stos[sp++] = b;
        }
    }
    return zasilane;
}

// automatyczne przelaczenie zasilania z drugiej strony pierscienia SN po wykryciu awarii
static int przelacz_pierscien(int id_awarii, int *stan, int *zamk) {
    int zmiany = 0;

    while (1) {
        uint64_t zasilane = wezly_zasilane(stan, zamk, id_awarii);
        int wybrana = -1;

        for (int i = 0; i < g_siec.n_l; i++) {
            if (zamk[i] != 0) continue;
            int u = g_siec.l[i].zrodlo;
            int v = g_siec.l[i].cel;
            if (!(zasilane & (1ULL << u))) continue;
            if (zasilane & (1ULL << v)) continue;
            if (v == id_awarii || stan[v] != STAN_OK) continue;
            wybrana = i;
            break;
        }
        if (wybrana == -1) break;

        int u = g_siec.l[wybrana].zrodlo;
        int v = g_siec.l[wybrana].cel;

        // otwarcie dotychczasowych martwych wejsc do wezla v, aby zachowac rozcieta petle
        for (int k = 0; k < g_siec.n_l; k++) {
            if (k != wybrana && g_siec.l[k].cel == v && zamk[k] != 0) {
                zamk[k] = 0;
                log_msg("pierscien SN: otwarto odcinek %d (%s -> %s)",
                        k, g_siec.w[g_siec.l[k].zrodlo].nazwa, g_siec.w[v].nazwa);
            }
        }
        zamk[wybrana] = 1;
        zmiany++;
        log_msg("pierscien SN: zamknieto zasilanie rezerwowe %d (%s -> %s)",
                wybrana, g_siec.w[u].nazwa, g_siec.w[v].nazwa);
    }

    if (zmiany > 0) {
        sem_lock(g_semid, SEM_MUTEX);
        for (int i = 0; i < g_siec.n_l; i++) {
            g_shm->l[i].zamknieta = zamk[i];
        }
        sem_unlock(g_semid, SEM_MUTEX);
    }
    return zmiany;
}

// rozeslanie SIGUSR2 (nagle zalamanie pogody / przeciazenie) do zrodel OZE i wezlow sieci
static void wyzwol_zalamanie_pogody(void) {
    for (int i = 0; i < g_n_pid; i++) {
        if (g_pid[i] > 0) kill(g_pid[i], SIGUSR2);
    }
    log_msg("wyslano SIGUSR2 (nagle zalamanie pogody)");
}

// rozeslanie SIGUSR1 do odbiorcow, gmin oraz kasy
static void wyzwol_rozliczenie(void) {
    for (int i = 0; i < g_n_pid; i++) {
        int t = g_siec.w[i].typ;
        if ((t == TYP_ODBIORCA || t == TYP_GMINA) && g_pid[i] > 0) {
            kill(g_pid[i], SIGUSR1);
        }
    }
    if (g_pid_kasa > 0) kill(g_pid_kasa, SIGUSR1);
    log_msg("wyslano SIGUSR1 (cykl rozliczeniowy)");
}

// aktualizacja maski odbiorcow bez zasilania po odebraniu pojedynczego zgloszenia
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
            long nowy = teraz + OKNO_ZGL_MS;
            long limit = *pierwsze_ms + MAX_OKNO_ZGL_MS;
            if (nowy > limit) nowy = limit;
            if (nowy > *termin_lok_ms) *termin_lok_ms = nowy;
        }
    } else if (z->typ == ZGL_POWROT) {
        if (!(*brak_maska & bit)) return;
        *brak_maska &= ~bit;
        log_msg("zgloszenie: powrot zasilania u %s (id %d)", g_siec.w[id].nazwa, id);

        for (int w = 0; w < g_siec.n_w; w++) {
            if (!(*aktywne_awarie & (1ULL << w))) continue;
            if (lokalizacja_odbiorcy_za(&g_siec, w) & bit) {
                *aktywne_awarie &= ~(1ULL << w);
            }
        }
    }
}

// lokalizacja uszkodzonego elementu, ewentualne przelaczenie pierscienia i wyslanie montera
static void uruchom_lokalizacje(uint64_t brak_maska, uint64_t *aktywne_awarie) {
    if (brak_maska == 0) return;

    int stan[MAX_W];
    int zamk[MAX_L];
    sem_lock(g_semid, SEM_MUTEX);
    for (int i = 0; i < g_siec.n_w; i++) stan[i] = g_shm->w[i].stan;
    for (int i = 0; i < g_siec.n_l; i++) zamk[i] = g_shm->l[i].zamknieta;
    sem_unlock(g_semid, SEM_MUTEX);

    int wynik[MAX_W];
    int ile = lokalizuj_aktywne(&g_siec, zamk, brak_maska, stan, wynik);
    for (int i = 0; i < ile; i++) {
        int id = wynik[i];
        uint64_t bit = 1ULL << id;
        if (*aktywne_awarie & bit) continue;
        *aktywne_awarie |= bit;

        log_msg("lokalizacja: awaria wezla %d (%s, %s)",
                id, g_siec.w[id].nazwa, typ_nazwa(g_siec.w[id].typ));

        // jezeli uszkodzony element lezy na pierscieniu SN, przelaczenie z drugiej strony petli
        przelacz_pierscien(id, stan, zamk);

        int prio = priorytet_wezla(&g_siec, id);
        zlecenie_t zl = { prio, ZLEC_NAPRAWA, id };
        if (msg_wyslij(g_kol_zlec, &zl, ZLEC_ROZMIAR, IPC_NOWAIT) == 0) {
            log_msg("zlecenie dla montera: napraw wezel %d (%s), priorytet %d (%s)",
                    id, g_siec.w[id].nazwa, prio, poziom_nazwa(prio));
        }
    }
}

int main(int argc, char **argv) {
    const char *plik_conf = (argc > 1) ? argv[1] : "config/siec_mala.conf";
    int czas_s = (argc > 2) ? atoi(argv[2]) : 3;

    if (log_init("dyspozytor") == -1) return 1;
    if (config_wczytaj(plik_conf, &g_siec) == -1) return 1;

    // kolejnosc atexit (LIFO): najpierw zamkniecie procesow potomnych, potem usuniecie IPC
    atexit(sprzatnij);
    atexit(zakoncz_procesy);

    ustaw_sygnaly();
    utworz_zasoby();
    uruchom_procesy(plik_conf);

    long teraz = czas_ms();
    long koniec_ms = 0;
    if (czas_s > 0) {
        log_msg("symulacja dziala %d s (albo do Ctrl+C)", czas_s);
        koniec_ms = teraz + czas_s * 1000L;
    } else {
        log_msg("symulacja dziala do Ctrl+C");
    }
    long nast_biling_ms = teraz + T_ROZLICZENIE_MS;

    // odblokowanie sygnalow w glownej petli przerywa blokujacy msgrcv przez EINTR
    SPRAWDZ(sigprocmask(SIG_SETMASK, &g_stara_maska, NULL), "sigprocmask odblokuj");

    uint64_t brak_maska = 0;
    uint64_t aktywne_awarie = 0;
    long pierwsze_ms = 0;
    long termin_lok_ms = 0;

    while (!g_stop) {
        zgloszenie_t z;
        while (msg_odbierz(g_kol_zgl, &z, ZGL_ROZMIAR, 0, IPC_NOWAIT) > 0) {
            obsluz_zgloszenie(&z, &brak_maska, &aktywne_awarie, &pierwsze_ms, &termin_lok_ms);
        }

        teraz = czas_ms();
        if (koniec_ms > 0 && teraz >= koniec_ms) break;

        if (termin_lok_ms > 0 && teraz >= termin_lok_ms) {
            termin_lok_ms = 0;
            pierwsze_ms = 0;
            uruchom_lokalizacje(brak_maska, &aktywne_awarie);
        }

        if (g_zalamanie) {
            g_zalamanie = 0;
            wyzwol_zalamanie_pogody();
        }

        if (g_rozlicz || teraz >= nast_biling_ms) {
            g_rozlicz = 0;
            nast_biling_ms = teraz + T_ROZLICZENIE_MS;
            wyzwol_rozliczenie();
        }

        // wyznaczenie najblizszego zdarzenia czasowego dla budzika SIGALRM
        long najblizszy = nast_biling_ms;
        if (koniec_ms > 0 && koniec_ms < najblizszy) najblizszy = koniec_ms;
        if (termin_lok_ms > 0 && termin_lok_ms < najblizszy) najblizszy = termin_lok_ms;

        long za_ile = najblizszy - teraz;
        if (za_ile < 1) za_ile = 1;
        ustaw_budzik_ms(za_ile);

        if (g_stop) break;

        g_budzik = 0;
        ssize_t n = msg_odbierz(g_kol_zgl, &z, ZGL_ROZMIAR, 0, 0);
        if (n > 0) {
            obsluz_zgloszenie(&z, &brak_maska, &aktywne_awarie, &pierwsze_ms, &termin_lok_ms);
        }
    }

    ustaw_budzik_ms(0);
    log_msg("koniec symulacji, zamykanie procesow");
    return 0;
}
