# Temat projektu: Pogotowie Energetyczne – Dyspozycja Ruchu, Przesył Energii i Usuwanie Awarii

**Autor:** Michał Dudnik  
**Nr albumu:** 158148  
**Link do repozytorium GitHub:** [https://github.com/TesshE/Symulacja_Sieci_Energetycznej_SO.git](https://github.com/TesshE/Symulacja_Sieci_Energetycznej_SO.git)

---

## 1. Opis ogólny i cel symulacji

Celem projektu jest stworzenie wieloprocesowej (oraz częściowo wielowątkowej) symulacji systemu elektroenergetycznego w środowisku Linux/POSIX z wykorzystaniem mechanizmów komunikacji międzyprocesowej (IPC). 

Symulacja odwzorowuje rzeczywistą strukturę sieci elektroenergetycznej – od wytwarzania energii w elektrowniach i źródłach OZE, przez jej przesył i transformację na różnych poziomach napięć (NN, WN, SN, nn) w zdefiniowanych topologiach, aż po pobór energii przez odbiorców końcowych, rozliczenia finansowe (Kasa) oraz reagowanie na awarie przez Dyspozytora i brygady monterów.

Zgodnie z wytycznymi projektowymi:
* Zrezygnowano ze sztucznego procesu „generatora awarii” – awarie generowane są losowo bezpośrednio w elementach infrastruktury sieciowej.
* Zrezygnowano z magazynu części oraz podnośnika koszowego jako zasobów blokujących.
* Przesył energii realizowany jest za pomocą **potoków (pipe / FIFO)**, którymi przesyłane są „pakiety energii” od źródeł przez stacje transformatorowe do punktów odbioru.

---

## 2. Struktura sieci energetycznej i topologie

Rejon dyspozytorski podzielony jest na poziomy napięć oraz odpowiadające im topologie połączeń:

### Poziomy napięć (linie przesyłowe – potoki `pipe` / `mkfifo`)
1. **NN – Najwyższe napięcie (400 kV / 220 kV):** Łączy kluczowe elektrownie ($N_1$) z głównymi węzłami sieci.
2. **WN – Wysokie napięcie (110 kV):** Zasila duże zakłady przemysłowe oraz Główne Punkty Zasilające – GPZ ($N_2$).
3. **SN – Średnie napięcie (15 kV / 20 kV):** Rozprowadza energię z GPZ do lokalnych stacji transformatorowych ($N_3$) oraz integruje odnawialne źródła energii (farmy wiatrowe i fotowoltaiczne).
4. **nn – Niskie napięcie (400 V / 230 V):** Dostarcza energię bezpośrednio do odbiorców końcowych ($N_4$): domów, mieszkań, firm oraz obwodów oświetlenia ulicznego.

### Zastosowane topologie sieci
* **Topologia siatkowa (wielokrotnie zamknięta):** Zastosowana w sieciach **NN** oraz dla kluczowych węzłów **WN**. Węzły połączone są wieloma potokami. Awaria jednej linii nie przerywa dostaw – energia płynie alternatywnymi ścieżkami.
* **Topologia pierścieniowa (pętlowa):** Zastosowana w miejskich sieciach **SN**. Stacje transformatorowe połączone są w pętlę (pracującą jako rozcięta). W przypadku awarii odcinka dyspozytor/automatyka przełącza zasilanie z drugiej strony pierścienia po krótkiej przerwie.
* **Topologia promieniowa (otwarta / drzewiasta):** Zastosowana w sieciach **nn** oraz wiejskich sieciach **SN**. Energia płynie jedną drogą od transformatora do odbiorców. Awaria odcinka odcina wszystkich odbiorców znajdujących się za miejscem uszkodzenia.

---

## 3. Architektura procesów i wątków

Symulacja opiera się na architekturze wieloprocesowej (`fork()`, `exec()`) bez aktywnego czekania (*busy waiting*):

1. **Dyspozytor (`dyspozytor` – proces główny):**
   * Zarządza cyklem życia symulacji, inicjalizuje zasoby IPC oraz tworzy infrastrukturę sieci.
   * Odbiera zgłoszenia o braku zasilania od odbiorców końcowych. Na podstawie topologii sieci oraz listy zgłoszeń lokalizuje uszkodzony element (np. jeśli brak prądu zgłasza 1 dom – awaria przyłącza nn; jeśli całe osiedle – awaria stacji trafo SN/nn).
   * Wysyła brygady monterów do naprawy usterek oraz zarządza przełączeniami w topologii pierścieniowej.
   * Wysyła `sygnał_1` (`SIGUSR1`) inicjujący cykl rozliczeniowy (odczyt liczników).
   * Po zakończeniu symulacji sprząta wszystkie zasoby systemowe i generuje raport końcowy.

2. **Źródła wytwarzania (`elektrownia`, `oze` – $N_1$ oraz część $N_3$ procesów):**
   * Produkują określoną w danej chwili liczbę pakietów energii (OZE uzależnione od losowych warunków pogodowych) i wtłaczają je do potoków wyjściowych (NN lub SN).
   * W przypadku niskiej generacji lub awarii elektrowni występują deficyty mocy (braki pakietów w potokach) lub całkowity **blackout** w rejonie.
   * Losowo ulegają awariom, wstrzymując produkcję do czasu interwencji.

3. **Węzły przesyłowe i stacje transformatorowe (`stacja_gpz`, `transformator` – $N_2, N_3$ procesów):**
   * Odbierają pakiety energii z potoków wejściowych wyższego napięcia i rozdzielają je na potoki wyjściowe niższego napięcia (zgodnie z topologią).
   * Losowo generują awarie (np. zwarcie, zerwanie linii za transformatorem), blokując przekazywanie pakietów dalej.

4. **Punkty poboru energii (`odbiorca` – $N_4$ procesów):**
   * Reprezentują domy, mieszkania, firmy oraz zakłady przemysłowe.
   * Pobierają pakiety energii ze swojego potoku zasilającego (linii przesyłowej).
   * **Licznik energii:** Każdy proces posiada własny licznik zużycia z możliwością zdalnego odczytu (udostępniany w pamięci dzielonej na żądanie).
   * **Rejestracja zdarzeń:** Zapisują w lokalnym logu zdarzenia: ilość pobranej energii, moment utraty zasilania (brak pakietów w potoku przez określony czas) oraz moment przywrócenia zasilania.
   * **Zgłaszanie awarii:** W przypadku wykrycia braku zasilania (gdy odbiorca nie jest odłączony za długi), wysyła komunikat zgłoszeniowy do Dyspozytora.
   * **Oświetlenie uliczne:** Realizowane jako **wątki (`pthread`)** wewnątrz procesów reprezentujących obwody miejskie/gminne/wiejskie w ściśle określonej topologii (szeregowej/promieniowej wzdłuż ulic). Za zużycie energii przez wątki oświetlenia płaci odpowiedni samorząd (miasto/gmina/wieś).

5. **Kasa / System Bilingowy (`kasa` – proces):**
   * Po otrzymaniu sygnału rozliczeniowego od Dyspozytora wykonuje zdalny odczyt liczników wszystkich odbiorców (oraz samorządów za oświetlenie).
   * Wystawia rachunki (wysyła komunikaty do odbiorców).
   * Monitoruje terminowość wpłat (odbiorcy losowo płacą w terminie lub z opóźnieniem).
   * W przypadku braku zapłaty w wyznaczonym czasie wysyła zlecenie do **Montera** o fizyczne odłączenie dłużnika od sieci. Po uregulowaniu zaległości wysyła zlecenie ponownego podłączenia.

6. **Ekipy Pogotowia Energetycznego / Monterzy (`monter` – $M$ procesów):**
   * Realizują dwa rodzaje zleceń:
     1. **Usuwanie awarii (od Dyspozytora):** Dojazd na miejsce, założenie blokady bezpieczeństwa na uszkodzony odcinek (semafor), symulacja czasu naprawy, zdjęcie blokady i przywrócenie przesyłu pakietów.
     2. **Windykacja / Przyłączenia (od Kasy):** Odcięcie dopływu energii (zamknięcie zaworu/blokada odbioru pakietów) dla dłużników oraz ponowne załączenie po opłaceniu rachunku.

---

## 4. Wykorzystane mechanizmy systemowe (Linux / POSIX)

* **Potoki nienazwane i nazwane (`pipe()`, `mkfifo()`):**
  * Kluczowy mechanizm przesyłu energii. Linie energetyczne (NN, WN, SN, nn) zaimplementowane są jako potoki, przez które przepływają struktury reprezentujące **pakiety energii** (zawierające m.in. ID źródła, moc pakietu, znacznik czasu).
  * Odbiorcy czytają z potoków w trybie nieblokującym (`O_NONBLOCK`) lub z użyciem `select()`/`poll()`, dzięki czemu brak danych w potoku przez zadany interwał pozwala natychmiast wykryć zanik napięcia bez zawieszania procesu.
* **Pamięć dzielona (`shmget`, `shmat`, `shmdt`, `shmctl`):**
  * Przechowuje aktualny stan topologii sieci (aktywne połączenia, stan łączników w pierścieniach), stany liczników zdalnego odczytu poszczególnych odbiorców oraz statusy brygad monterskich.
* **Semafory System V (`semget`, `semop`, `semctl`):**
  * Synchronizacja dostępu do pamięci dzielonej (mutexy).
  * Zabezpieczenie prac na liniach (LOTO – *Lockout/Tagout*): gwarancja, że podczas naprawy danej linii lub stacji transformatorowej żaden proces nie wznowi przesyłu pakietów (ochrona życia monterów).
  * Kontrola odcięcia dłużników (blokada dostępu odbiorcy do potoku zasilającego).
* **Kolejki komunikatów (`msgget`, `msgsnd`, `msgrcv`):**
  * **Kolejka zgłoszeń awarii:** Odbiorcy końcowi $\rightarrow$ Dyspozytor.
  * **Kolejka dyspozytorska:** Dyspozytor $\rightarrow$ Monterzy (z priorytetami: awarie sieci NN/WN/SN mają wyższy priorytet niż pojedyncze przyłącza nn).
  * **Kolejka rozliczeniowa i windykacyjna:** Kasa $\leftrightarrow$ Odbiorcy (rachunki i potwierdzenia wpłat) oraz Kasa $\rightarrow$ Monterzy (zlecenia odłączenia/podłączenia dłużników).
* **Sygnały (`sigaction`):**
  * `SIGUSR1` (*Sygnał_1*): Wysyłany przez Dyspozytora do Kasy oraz procesów odbiorczych – wyzwala zdalny odczyt liczników i cykl wystawiania rachunków.
  * `SIGUSR2`: Symulacja nagłego załamania pogody / przeciążenia – gwałtowny spadek generacji w farmach fotowoltaicznych/wiatrowych oraz wzrost prawdopodobieństwa awarii na liniach napowietrznych.
  * `SIGINT` / `SIGTERM`: Bezpieczne zakończenie symulacji – zapisanie logów zdarzeń liczników, zamknięcie wszystkich potoków, zakończenie procesów potomnych (`waitpid`) i usunięcie zasobów IPC (`IPC_RMID`).

---

## 5. Planowane testy symulacji

1. **Test topologii sieci i lokalizacji awarii przez Dyspozytora:**
   * *Przebieg:* Wymuszenie awarii na wybranej stacji transformatorowej SN/nn zasilającej 5 procesów domów (topologia promieniowa) oraz na jednym odcinku pętli SN (topologia pierścieniowa).
   * *Oczekiwany rezultat:* Procesy domów wykrywają brak pakietów energii w potokach, logują utratę zasilania i wysyłają zgłoszenia. Dyspozytor na podstawie korelacji zgłoszeń poprawnie identyfikuje uszkodzony transformator (zamiast wysyłać 5 ekip do pojedynczych domów), a w przypadku pierścienia SN przełącza zasilanie z drugiej strony pętli.
2. **Test deficytu mocy i blackoutu:**
   * *Przebieg:* Wysłanie sygnału `SIGUSR2` (spadek produkcji OZE) przy jednoczesnej awarii jednej z elektrowni głównych ($N_1$).
   * *Oczekiwany rezultat:* W potokach przesyłowych zaczyna brakować pakietów energii. Węzły przesyłowe (GPZ) ograniczają dystrybucję, co skutkuje kaskadowym brakiem zasilania w wybranych fragmentach sieci (blackout), poprawnie rejestrowanym przez liczniki odbiorców.
3. **Test cyklu bilingowego, windykacji i ponownego podłączenia:**
   * *Przebieg:* Wyzwolenie przez Dyspozytora sygnału rozliczeniowego (`SIGUSR1`). Jeden z procesów odbiorczych celowo wstrzymuje płatność rachunku, a po odłączeniu reguluje należność.
   * *Oczekiwany rezultat:* Kasa poprawnie odczytuje stan licznika z pamięci dzielonej, po upływie terminu wysyła zlecenie do Montera, który blokuje odbiorcy możliwość pobierania pakietów z potoku. Po opłaceniu rachunku Monter zdejmuje blokadę, a odbiorca rejestruje przywrócenie zasilania.
4. **Test wielowątkowego oświetlenia ulicznego i rozliczeń samorządu:**
   * *Przebieg:* Uruchomienie procesu gminy zawierającego 10 wątków lamp ulicznych w topologii szeregowej. Przerwanie ciągłości w 4. węźle oświetlenia.
   * *Oczekiwany rezultat:* Lampy od 1 do 3 działają i naliczają zużycie na konto gminy, natomiast wątki od 4 do 10 rejestrują brak zasilania. Rachunek zbiorczy trafia do procesu gminy.
5. **Test bezpieczeństwa LOTO i czyszczenia zasobów IPC:**
   * *Przebieg:* Weryfikacja za pomocą semaforów, czy podczas naprawy linii przez Montera żaden pakiet energii nie trafia do naprawianego potoku, a następnie zakończenie programu sygnałem `SIGINT`.
   * *Oczekiwany rezultat:* Brak zakleszczeń (*deadlock*), poprawne wygenerowanie logów liczników oraz całkowity brak pozostałości w systemie (weryfikacja poleceniem `ipcs -a` oraz brak wiszących plików FIFO).