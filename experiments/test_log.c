#include "log.h"

int main(void) {
    if (log_init("test") == -1) return 1;
    log_msg("hej %d", 42);
    log_close();
    return 0;
}
