#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
#include "wezel.h"
#include "ipc.h"
#include "log.h"

// okno pomiaru podazy mocy w GPZ i minimalna liczba pakietow na tick dla jednej linii
#define OKNO_DEFICYTU_MS   (5 * TICK_MS)
#define MIN_PAK_NA_WYJSCIE 3

// wyslanie pakietu tylko w obrebie pierwszych limit_akt aktywnych (zamknietych) wyjsc
static int wyslij_z_limitem(kontekst_t *k, const int *fd, int limit_akt,
                            int *nastepny, const pakiet_t *p) {
    if (limit_akt <= 0) return -1;

    int aktywne[MAX_L];
    int n_akt = 0;
    for (int i = 0; i < k->n_wy; i++) {
        if (k->shm->l[k->wy[i]].zamknieta) {
            aktywne[n_akt++] = i;
        }
    }
    if (n_akt == 0) return -1;
    if (limit_akt >= n_akt) {
        return wezel_wyslij(k, fd, nastepny, p);
    }

    for (int proba = 0; proba < limit_akt; proba++) {
        int slot = (*nastepny) % limit_akt;
        *nastepny = slot + 1;
        int i = aktywne[slot];
        int linia = k->wy[i];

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

// wspolny program dla gpz oraz trafo:
// odbiera pakiety z wejsc, rozdziela je na wyjscia, a w GPZ ogranicza dystrybucje przy deficycie
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_we == 0 || k.n_wy == 0) {
        log_msg("stacja bez wejscia albo wyjscia, oczekiwanie na koniec");
        wezel_czekaj_na_koniec();
        wezel_stop(&k);
        return 0;
    }

    int fd_wy[MAX_L];
    for (int i = 0; i < k.n_wy; i++) {
        fd_wy[i] = wezel_otworz_linie(&k, k.wy[i], O_WRONLY | O_NONBLOCK);
        if (fd_wy[i] == -1) return 1;
    }

    struct pollfd pfd[MAX_L];
    for (int i = 0; i < k.n_we; i++) {
        pfd[i].fd = wezel_otworz_linie(&k, k.we[i], O_RDONLY | O_NONBLOCK);
        if (pfd[i].fd == -1) return 1;
        pfd[i].events = POLLIN;
    }

    log_msg("start (%s): %d wejsc, %d wyjsc", typ_nazwa(k.typ), k.n_we, k.n_wy);

    int nastepny = 0;
    long przekazane = 0, zgubione = 0, wyrzucone = 0, odciete_deficyt = 0;
    int dziala = 1;
    long teraz = czas_ms();
    long nast_tick = teraz + TICK_MS;

    // stan ograniczania dystrybucji przy deficycie mocy w GPZ (po krotkim rozruchu procesow)
    int limit_wy = k.n_wy;
    int w_deficycie = 0;
    int rozruch = 1;
    long odebrane_okno = 0;
    long poczatek_okna = teraz;

    while (!g_koniec) {
        int r = poll(pfd, (nfds_t)k.n_we, TICK_MS);
        if (r == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        teraz = czas_ms();
        if (teraz >= nast_tick) {
            nast_tick = teraz + TICK_MS;
            dziala = wezel_tick_awarii(&k);
        }

        if (r > 0) {
            for (int i = 0; i < k.n_we; i++) {
                if (pfd[i].revents & (POLLERR | POLLNVAL)) {
                    log_msg("blad na linii wejsciowej %d", k.we[i]);
                    g_koniec = 1;
                    break;
                }
                if (!(pfd[i].revents & POLLIN)) continue;

                pakiet_t p;
                ssize_t n;
                while ((n = read(pfd[i].fd, &p, sizeof p)) == (ssize_t)sizeof p) {
                    if (!dziala) {
                        wyrzucone++;
                        continue;
                    }
                    odebrane_okno += p.moc;

                    int wys;
                    if (k.typ == TYP_GPZ && w_deficycie) {
                        wys = wyslij_z_limitem(&k, fd_wy, limit_wy, &nastepny, &p);
                        if (wys == -1 && limit_wy == 0) odciete_deficyt++;
                    } else {
                        wys = wezel_wyslij(&k, fd_wy, &nastepny, &p);
                    }

                    if (wys == 0) przekazane++;
                    else zgubione++;

                    if ((przekazane + zgubione) % 100 == 0) {
                        log_msg("przekazane %ld, zgubione %ld", przekazane, zgubione);
                    }
                }
                if (n == -1 && errno != EAGAIN) perror("read");
            }
        }

        if (k.typ == TYP_GPZ && rozruch && teraz - poczatek_okna >= 3 * TICK_MS) {
            rozruch = 0;
            odebrane_okno = 0;
            poczatek_okna = teraz;
        }

        // ocena bilansu mocy na wejsciu GPZ co OKNO_DEFICYTU_MS
        if (k.typ == TYP_GPZ && !rozruch && dziala && teraz - poczatek_okna >= OKNO_DEFICYTU_MS) {
            long trwanie = teraz - poczatek_okna;
            long przeliczone = (odebrane_okno * OKNO_DEFICYTU_MS) / trwanie;

            int n_akt = 0;
            for (int i = 0; i < k.n_wy; i++) {
                if (k.shm->l[k.wy[i]].zamknieta) n_akt++;
            }

            int prog_jednej = MIN_PAK_NA_WYJSCIE * (OKNO_DEFICYTU_MS / TICK_MS);
            int potrzeba = n_akt * prog_jednej;

            if (n_akt > 0 && przeliczone < potrzeba) {
                int nowy_limit = (int)(przeliczone / prog_jednej);
                if (!w_deficycie || nowy_limit != limit_wy) {
                    log_msg("DEFICYT MOCY (wejscie %ld/%d pak.): ograniczenie dystrybucji do %d z %d linii",
                            przeliczone, potrzeba, nowy_limit, n_akt);
                }
                w_deficycie = 1;
                limit_wy = nowy_limit;
            } else if (w_deficycie) {
                w_deficycie = 0;
                limit_wy = k.n_wy;
                log_msg("koniec deficytu mocy: przywrocono pelna dystrybucje (%d linii)", n_akt);
            }

            odebrane_okno = 0;
            poczatek_okna = teraz;
        }
    }

    for (int i = 0; i < k.n_we; i++) close(pfd[i].fd);
    for (int i = 0; i < k.n_wy; i++) close(fd_wy[i]);
    log_msg("koniec: przekazane %ld, zgubione %ld, wyrzucone w awarii %ld, deficyt %ld, wstrzymane LOTO %ld",
            przekazane, zgubione, wyrzucone, odciete_deficyt, k.zablokowane_loto);
    wezel_stop(&k);
    return 0;
}
