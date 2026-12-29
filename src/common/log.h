#ifndef LOG_H
#define LOG_H

// otwarcie pliku logs/<nazwa>.log, 0 = ok, -1 = blad
int  log_init(const char *nazwa);

// zapis komunikatu z czasem [HH:MM:SS.mmm] i nazwa procesu (bezpieczny dla watkow)
void log_msg(const char *fmt, ...);

// zamkniecie pliku logu
void log_close(void);

#endif
