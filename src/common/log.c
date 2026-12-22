#include "log.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <sys/stat.h>
#include <errno.h>

static FILE *g_plik = NULL; 
static char  g_nazwa[32];     

int log_init(const char *nazwa) {
    char sciezka[64];

    snprintf(g_nazwa, sizeof g_nazwa, "%s", nazwa);
    snprintf(sciezka, sizeof sciezka, "logs/%s.log", nazwa);

    if (mkdir("logs", 0755) == -1 && errno != EEXIST) {
        perror("mkdir");
        return -1;
    }

    g_plik = fopen(sciezka, "a");
    if (g_plik == NULL) {
        perror("fopen");
        return -1;
    }
    return 0;
}

void log_msg(const char *fmt, ...) {
    if (g_plik == NULL) return;

    struct timespec ts;
    struct tm tm;
    char buf[16];

    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    strftime(buf, sizeof buf, "%H:%M:%S", &tm);

    // naglowek: [HH:MM:SS.mmm] [nazwa]
    fprintf(g_plik, "[%s.%03ld] [%s] ", buf, ts.tv_nsec / 1000000, g_nazwa);

    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_plik, fmt, ap);
    va_end(ap);

    fputc('\n', g_plik);
    fflush(g_plik);
}

void log_close(void) {
    if (g_plik != NULL) {
        fclose(g_plik);
        g_plik = NULL;
    }
}
