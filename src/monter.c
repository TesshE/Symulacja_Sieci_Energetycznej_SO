#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <sys/sem.h>
#include "config.h"
#include "dane.h"
#include "ipc.h"
#include "komunikaty.h"
#include "pakiet.h"
#include "log.h"

#define CZAS_DOJAZDU_MS (2 * TICK_MS)
#define CZAS_NAPRAWY_MS (4 * TICK_MS)

static volatile sig_atomic_t g_koniec = 0;

static void obsluga_sigterm(int sig) {
    (void)sig;
    g_koniec = 1;
}

// uspienie na zadana liczbe ms, przerywane natychmiast przez SIGTERM
static void czekaj_ms(int ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    while (!g_koniec && nanosleep(&ts, &ts) == -1) {
        if (errno != EINTR) break;
    }
}

// opuszczenie semafora linii bez SEM_UNDO (trwala blokada zaworu dluznika)
static int zamknij_zawor_linii(int semid, int linia) {
    struct sembuf op = { (unsigned short)SEM_LINIA(linia), -1, 0 };
    while (semop(semid, &op, 1) == -1) {
        if (errno == EINTR) {
            if (g_koniec) return -1;
            continue;
        }
        perror("semop zawor");
        return -1;
    }
    return 0;
}

// naprawa uszkodzonego wezla z zabezpieczeniem LOTO na wszystkich jego liniach
static void napraw_wezel(int nr, const char *katalog, const siec_cfg_t *siec,
                         shm_t *shm, int semid, int id_wezla) {
    const char *nazwa = siec->w[id_wezla].nazwa;

    sem_lock(semid, SEM_MUTEX);
    shm->monter_zajety[nr] = 1;
    sem_unlock(semid, SEM_MUTEX);

    log_msg("dojazd do awarii wezla %d (%s)", id_wezla, nazwa);
    czekaj_ms(CZAS_DOJAZDU_MS);
    if (g_koniec) {
        sem_lock(semid, SEM_MUTEX);
        shm->monter_zajety[nr] = 0;
        sem_unlock(semid, SEM_MUTEX);
        return;
    }

    // zebranie linii polaczonych z wezlem w kolejnosci rosnacych id (brak zakleszczen)
    // pominiecie linii prowadzacych do odbiorcow juz odcietych za dlugi (semafor juz = 0)
    int linie[MAX_L];
    int fd_sprawdz[MAX_L];
    int n_linii = 0;

    sem_lock(semid, SEM_MUTEX);
    for (int i = 0; i < siec->n_l; i++) {
        if (siec->l[i].zrodlo == id_wezla || siec->l[i].cel == id_wezla) {
            int cel = siec->l[i].cel;
            if (shm->m[cel].odlaczony) continue;
            linie[n_linii] = i;
            fd_sprawdz[n_linii] = -1;
            n_linii++;
        }
    }
    sem_unlock(semid, SEM_MUTEX);

    // zalozenie blokad LOTO i oproznienie pakietow sprzed zalozenia blokady
    int zalozone = 0;
    for (int i = 0; i < n_linii; i++) {
        if (sem_lock(semid, SEM_LINIA(linie[i])) == -1) break;
        zalozone++;

        char sciezka[96];
        fifo_sciezka(katalog, linie[i], sciezka, sizeof sciezka);
        int fd = open(sciezka, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd != -1) {
            pakiet_t kosz;
            while (read(fd, &kosz, sizeof kosz) > 0) {}
            fd_sprawdz[i] = fd;
        }
    }

    sem_lock(semid, SEM_MUTEX);
    shm->w[id_wezla].stan = STAN_NAPRAWA;
    sem_unlock(semid, SEM_MUTEX);

    log_msg("LOTO zalozone na wezle %d (%s), zablokowanych linii: %d",
            id_wezla, nazwa, zalozone);

    czekaj_ms(CZAS_NAPRAWY_MS);

    // weryfikacja przed zdjeciem LOTO, czy zaden pakiet nie trafil do naprawianych rur
    if (!g_koniec) {
        int przeciek = 0;
        for (int i = 0; i < zalozone; i++) {
            if (fd_sprawdz[i] == -1) continue;
            pakiet_t p;
            if (read(fd_sprawdz[i], &p, sizeof p) > 0) przeciek = 1;
        }
        if (przeciek) {
            log_msg("BLAD LOTO: pakiet trafil do naprawianej linii!");
        } else {
            log_msg("LOTO ok: 0 pakietow w zablokowanych liniach podczas naprawy");
        }

        sem_lock(semid, SEM_MUTEX);
        shm->w[id_wezla].stan = STAN_OK;
        sem_unlock(semid, SEM_MUTEX);
    }

    // zamkniecie deskryptorow testowych i zdjecie blokad LOTO
    for (int i = 0; i < zalozone; i++) {
        if (fd_sprawdz[i] != -1) close(fd_sprawdz[i]);
        sem_unlock(semid, SEM_LINIA(linie[i]));
    }

    sem_lock(semid, SEM_MUTEX);
    shm->monter_zajety[nr] = 0;
    sem_unlock(semid, SEM_MUTEX);

    if (!g_koniec) {
        log_msg("naprawiono wezel %d (%s), LOTO zdjete", id_wezla, nazwa);
    }
}

// fizyczne odlaczenie lub ponowne podlaczenie odbiorcy na zlecenie kasy
static void obsluz_windykacje(int nr, const char *katalog, const siec_cfg_t *siec,
                              shm_t *shm, int semid, int typ_zlec, int id_wezla) {
    int linia_we = -1;
    for (int i = 0; i < siec->n_l; i++) {
        if (siec->l[i].cel == id_wezla) {
            linia_we = i;
            break;
        }
    }
    if (linia_we == -1) return;

    sem_lock(semid, SEM_MUTEX);
    shm->monter_zajety[nr] = 1;
    sem_unlock(semid, SEM_MUTEX);

    czekaj_ms(CZAS_DOJAZDU_MS);
    if (!g_koniec) {
        if (typ_zlec == ZLEC_ODLACZ) {
            sem_lock(semid, SEM_MUTEX);
            int juz = shm->m[id_wezla].odlaczony;
            sem_unlock(semid, SEM_MUTEX);

            if (!juz && zamknij_zawor_linii(semid, linia_we) == 0) {
                // oproznienie resztek z potoku po zamknieciu zaworu
                char sciezka[96];
                fifo_sciezka(katalog, linia_we, sciezka, sizeof sciezka);
                int fd = open(sciezka, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd != -1) {
                    pakiet_t kosz;
                    while (read(fd, &kosz, sizeof kosz) > 0) {}
                    close(fd);
                }

                sem_lock(semid, SEM_MUTEX);
                shm->m[id_wezla].odlaczony = 1;
                sem_unlock(semid, SEM_MUTEX);
                log_msg("odlaczono dluznika %d (%s), zablokowana linia %d",
                        id_wezla, siec->w[id_wezla].nazwa, linia_we);
            }
        } else if (typ_zlec == ZLEC_PODLACZ) {
            sem_lock(semid, SEM_MUTEX);
            int byl_odlaczony = shm->m[id_wezla].odlaczony;
            shm->m[id_wezla].odlaczony = 0;
            sem_unlock(semid, SEM_MUTEX);

            if (byl_odlaczony) {
                sem_ustaw(semid, SEM_LINIA(linia_we), 1);
                log_msg("ponownie podlaczono odbiorce %d (%s), odblokowana linia %d",
                        id_wezla, siec->w[id_wezla].nazwa, linia_we);
            }
        }
    }

    sem_lock(semid, SEM_MUTEX);
    shm->monter_zajety[nr] = 0;
    sem_unlock(semid, SEM_MUTEX);
}

// uruchomienie: ./bin/monter <katalog> <nr_montera> <plik.conf>
int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "uzycie: %s katalog nr plik.conf\n", argv[0]);
        return 1;
    }

    const char *katalog = argv[1];
    int nr = atoi(argv[2]);

    siec_cfg_t siec;
    if (config_wczytaj(argv[3], &siec) == -1) return 1;
    if (nr < 0 || nr >= MAX_M) return 1;

    char nazwa_logu[32];
    snprintf(nazwa_logu, sizeof nazwa_logu, "monter_%d", nr);
    if (log_init(nazwa_logu) == -1) return 1;

    key_t k_shm = ipc_klucz(katalog, 'M');
    key_t k_sem = ipc_klucz(katalog, 'S');
    key_t k_zlec = ipc_klucz(katalog, 'L');
    if (k_shm == -1 || k_sem == -1 || k_zlec == -1) return 1;

    shm_t *shm = shm_dolacz(k_shm);
    if (shm == NULL) return 1;
    int semid = sem_dolacz(k_sem);
    int kol_zlec = msg_dolacz(k_zlec);
    if (semid == -1 || kol_zlec == -1) return 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = obsluga_sigterm;
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction SIGTERM");
        return 1;
    }
    sa.sa_handler = SIG_IGN;
    if (sigaction(SIGINT, &sa, NULL) == -1 ||
        sigaction(SIGUSR1, &sa, NULL) == -1 ||
        sigaction(SIGUSR2, &sa, NULL) == -1) {
        perror("sigaction IGN");
        return 1;
    }

    log_msg("start brygady monterskiej nr %d", nr);

    while (!g_koniec) {
        zlecenie_t zl;
        // ujemny typ -PRIO_MAX wybiera najpierw zlecenia o najmniejszym mtype (NN=1 .. windykacja=5)
        ssize_t n = msg_odbierz(kol_zlec, &zl, ZLEC_ROZMIAR, -PRIO_MAX, 0);
        if (n == -1) {
            if (errno == EINTR) continue;
            break;
        }
        if (zl.id_wezla < 0 || zl.id_wezla >= siec.n_w) continue;

        if (zl.typ == ZLEC_NAPRAWA) {
            log_msg("odebrano zlecenie naprawy wezla %d (%s), priorytet %ld",
                    zl.id_wezla, siec.w[zl.id_wezla].nazwa, zl.mtype);
            napraw_wezel(nr, katalog, &siec, shm, semid, zl.id_wezla);
        } else {
            log_msg("odebrano zlecenie windykacyjne typ=%d dla wezla %d (%s)",
                    zl.typ, zl.id_wezla, siec.w[zl.id_wezla].nazwa);
            obsluz_windykacje(nr, katalog, &siec, shm, semid, zl.typ, zl.id_wezla);
        }
    }

    log_msg("koniec pracy montera %d", nr);
    shm_odlacz(shm);
    log_close();
    return 0;
}
