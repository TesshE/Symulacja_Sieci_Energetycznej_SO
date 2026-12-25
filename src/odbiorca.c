#include "wezel.h"
#include "log.h"

// na razie tylko szkielet, odbieranie pakietow bedzie w kroku 15
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    log_msg("start, odbiorca");
    wezel_czekaj_na_koniec();
    log_msg("dostalem SIGTERM, koncze");

    wezel_stop(&k);
    return 0;
}
