#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
#include "wezel.h"
#include "log.h"

// ten program jest i dla gpz, i dla trafo
// czyta pakiety ze wszystkich linii wejsciowych i rozdziela je na wyjsciowe
// w awarii pakiety sa czytane, ale wyrzucane (stacja nic nie przekazuje dalej)
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    if (k.n_we == 0 || k.n_wy == 0) {
        log_msg("stacja bez wejscia albo wyjscia, nic nie robie");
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
    long przekazane = 0, zgubione = 0, wyrzucone = 0;
    int dziala = 1;
    long nast_tick = czas_ms() + TICK_MS;

    while (!g_koniec) {
        // czekam na pakiet na ktorymkolwiek wejsciu, ale najwyzej jeden tick
        int r = poll(pfd, k.n_we, TICK_MS);
        if (r == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        // raz na tick sprawdzam awarie
        if (czas_ms() >= nast_tick) {
            nast_tick += TICK_MS;
            dziala = wezel_tick_awarii(&k);
        }

        if (r == 0) continue;

        for (int i = 0; i < k.n_we; i++) {
            if (pfd[i].revents & (POLLERR | POLLNVAL)) {
                log_msg("blad na linii wejsciowej %d", k.we[i]);
                g_koniec = 1;
                break;
            }
            if (!(pfd[i].revents & POLLIN)) continue;

            // czytam wszystko co jest w tej linii
            pakiet_t p;
            ssize_t n;
            while ((n = read(pfd[i].fd, &p, sizeof p)) == (ssize_t)sizeof p) {
                if (!dziala) {
                    wyrzucone++;
                    continue;
                }
                if (wezel_wyslij(&k, fd_wy, &nastepny, &p) == 0) przekazane++;
                else zgubione++;

                if ((przekazane + zgubione) % 100 == 0) {
                    log_msg("przekazane %ld, zgubione %ld", przekazane, zgubione);
                }
            }
            if (n == -1 && errno != EAGAIN) perror("read");
        }
    }

    log_msg("koniec: przekazane %ld, zgubione %ld, wyrzucone w awarii %ld, wstrzymane LOTO %ld",
            przekazane, zgubione, wyrzucone, k.zablokowane_loto);
    wezel_stop(&k);
    return 0;
}
