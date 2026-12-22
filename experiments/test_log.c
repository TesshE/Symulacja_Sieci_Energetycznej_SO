#include "log.h"
int main(void) {
    log_init("test");
    log_msg("hej %d", 42);
    log_close();
    return 0;
}