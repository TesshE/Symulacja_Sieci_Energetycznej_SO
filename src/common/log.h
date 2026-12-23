#ifndef LOG_H
#define LOG_H

// otwiera plik logs/<nazwa>.log, zwraca 0 jak ok, -1 jak blad
int  log_init(const char *nazwa);

// dziala jak printf, ale dodaje na poczatku godzine i nazwe, a na koncu \n
void log_msg(const char *fmt, ...);

void log_close(void);
#endif
