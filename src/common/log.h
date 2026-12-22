#ifndef LOG_H
#define LOG_H

// Otwiera plik logu logs/<nazwa>.log. Zwraca 0 gdy OK, -1 gdy blad.
int  log_init(const char *nazwa);

// Dziala jak printf, ale dopisuje [HH:MM:SS.mmm] [nazwa] na poczatku i \n na koncu.
void log_msg(const char *fmt, ...);

void log_close(void);
#endif