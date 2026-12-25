#include "wezel.h"
#include "log.h"

// na razie tylko szkielet, lampy (watki) beda w kroku 28
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    log_msg("start, gmina, lamp: %d", k.param);
    wezel_czekaj_na_koniec();
    log_msg("dostalem SIGTERM, koncze");

    wezel_stop(&k);
    return 0;
}
