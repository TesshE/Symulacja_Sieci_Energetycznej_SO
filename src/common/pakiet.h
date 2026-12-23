#ifndef PAKIET_H
#define PAKIET_H

// pakiet energii, ktory plynie potokami
typedef struct {
    int  src_id;   // id zrodla, ktore wyslalo pakiet
    int  moc;      // moc pakietu
    long ts_ms;    // czas wyslania w ms
} pakiet_t;

// 16 bajtow, dzieki temu zapis do potoku jest atomowy (mniej niz PIPE_BUF)
_Static_assert(sizeof(pakiet_t) == 16, "pakiet_t powinien miec 16 bajtow");

#endif
