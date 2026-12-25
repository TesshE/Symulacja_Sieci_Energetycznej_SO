# Architektura / Architecture – Pogotowie Energetyczne

Spec: `Dudnik_Michał_158148_opis_Symulacja_Pogotowia_Energetycznego.md` (source of truth).
Language: **C (C11), Linux/POSIX**, `gcc`, `make`. Windows users: develop inside **WSL2** (Ubuntu) – System V IPC and FIFOs do not exist natively on Windows.

## 1. Key design decisions (and why)

| Decision | Reason |
|---|---|
| **Network described in a text file** (`config/siec.conf`), parsed by `dyspozytor` | Topology (mesh/ring/radial) is data, not code. Tests = different config files. |
| **Dyspozytor creates everything, then `fork`+`exec`s each node** with args `./bin/node_X <id>` | Matches spec (`fork()`, `exec()`), each role = its own small binary. |
| **One FIFO per directed line** `/tmp/energia_<pid>/L<id>`, kept open `O_RDWR` by the dispatcher for the whole run | Spec: energy flows through pipes. Directed = simple reasoning. Dispatcher as permanent "reader" means nodes never get `ENXIO`, no retry loops. |
| **Node programs started as** `./bin/<prog> <katalog> <id> <plik.conf>`; common startup in `src/common/wezel.c` | Every node needs the same init (config, log, shm, sem, SIGTERM). |
| **Energy packet = fixed 16-byte struct** | Writes < `PIPE_BUF` (4096) are atomic → no interleaving between writers. |
| **Writers use `O_NONBLOCK`; full pipe ⇒ packet dropped** | No busy-wait, no deadlock if a consumer is cut off. |
| **Readers use `poll()` with timeout** | Timeout = "no voltage" detection without busy waiting. |
| **Global "tick" (e.g. 100 ms)**, each source emits N packets per tick | Deterministic, easy to reason about and test. |
| **One shared-memory segment** with fixed-size arrays (nodes, lines, meters, monters) | No pointers inside shm – only indices. |
| **Semaphore set**: `[0]` = shm mutex, `[1..L]` = one LOTO semaphore per line/node | Clear separation of the two roles of semaphores in the spec. |
| **3 message queues**: reports (odbiorca→dyspozytor), jobs (dyspozytor/kasa→monter), billing (kasa↔odbiorca) | Matches spec. Priority via `msgrcv(..., msgtyp = -N)` (lowest `mtype` first). |
| **Faults are random inside each node** (probability per tick), no "fault generator" process | Spec requirement. |
| **Cleanup in ONE place** (dyspozytor signal handler + `atexit`-style routine) | Spec test #5: `ipcs -a` must be empty. |

## 2. Voltage levels & topologies

```
 NN (mesh)          WN (mesh, key nodes)      SN (ring / radial)       nn (radial)
 elektrownia ─┐                                ┌─ trafo ─ trafo ─┐       trafo ─ odbiorca
 elektrownia ─┼─ GPZ ══ GPZ ══ GPZ ─────────── ┤                 │       trafo ─ odbiorca
 oze (SN) ────┘          │                     └─ trafo ─ trafo ─┘       gmina (N threads)
                          └ zakład przemysłowy
```
* **Mesh:** a node has several input and several output FIFOs; it forwards round-robin over *healthy* outputs → a dead line is bypassed.
* **Ring (SN):** stations connected in a loop, fed from a GPZ. One segment is *normally open* (flag in shm). On a fault the dispatcher closes the open point and opens the faulty segment (flag flip in shm, under mutex). Stations forward only along segments whose flag says "closed".
* **Radial:** a tree. A fault cuts off the whole subtree.

## 3. Processes (binaries in `src/`)

| Binary | Count | Does |
|---|---|---|
| `dyspozytor` | 1 | parse config, create IPC+FIFOs, spawn nodes, correlate reports, dispatch monters, ring switching, `SIGUSR1` billing trigger, cleanup, final report |
| `elektrownia` | N1 | each tick emits packets into output FIFOs; random fault |
| `oze` | few | like elektrownia, output depends on random "weather"; reacts to `SIGUSR2` |
| `stacja` (GPZ & trafo – one binary, parameter = type) | N2+N3 | `poll()` inputs → forward to outputs; random fault; honours LOTO semaphore |
| `odbiorca` | N4 | reads its FIFO; counter in shm; local log; reports outage after `T_BRAK` ticks; pays bills; honours "disconnected" flag |
| `gmina` | few | 1 process, **K pthreads = street lamps in series** (lamp *i* gets power only if lamp *i-1* got it); bill goes to the gmina |
| `kasa` | 1 | on `SIGUSR1` reads all meters from shm, sends bills, tracks payments, orders disconnect/reconnect |
| `monter` | M | waits on job queue; fault job → LOTO semaphore, sleep(repair), release; billing job → set/clear "disconnected" flag |

## 4. Shared data (`src/common/`)

```c
typedef struct { int src_id; int moc; long ts_ms; } pakiet_t;     // 16 B on x86-64 → check with static_assert
typedef enum { OK, AWARIA, NAPRAWA } stan_t;
typedef struct { int type; stan_t stan; pid_t pid; int parent_or_ring_info; } wezel_t;
typedef struct { int from, to; int closed; /* ring switch */ } linia_t;
typedef struct { long total_packets; int odlaczony; int naleznosc; } licznik_t;
typedef struct { wezel_t w[MAX_W]; linia_t l[MAX_L]; licznik_t m[MAX_O]; int monter_busy[MAX_M]; } shm_t;
```
Message structs always start with `long mtype`.

## 5. Fault localisation (dispatcher algorithm)

1. Receive outage reports for a **window** (e.g. 2 s) into a set.
2. Build the supply tree from the config. For each node compute: *all leaf consumers below it reported?*
3. Pick the **highest** node whose entire subtree reported (and whose parent's subtree didn't fully report) → that node/line is faulty. 1 house reporting ⇒ its `nn` connection; a whole estate ⇒ the trafo.
4. Ring: if the faulty element is on a ring, try switching first; if consumers recover, no monter needed for supply (monter still repairs the segment).
5. Send job with priority = voltage level (NN=1 … nn=4).

## 6. Signals

* `SIGUSR1` dyspozytor → kasa + odbiorcy (billing cycle). `SIGUSR2` → OZE (weather drop, also raises line fault probability).
* `SIGINT/SIGTERM` → dyspozytor: `kill` children, `waitpid`, log flush, `IPC_RMID`, `unlink` FIFOs. Children ignore `SIGINT` (dyspozytor is the sole coordinator) and exit on `SIGTERM`.
* Use `sigaction`, handlers only set `volatile sig_atomic_t` flags.

## 7. Directory layout

```
config/    siec_mala.conf  siec_pelna.conf  siec_pierscien.conf ...
src/common/  ipc.c ipc.h  log.c log.h  pakiet.h  config.c config.h  util.h
src/         dyspozytor.c elektrownia.c oze.c stacja.c odbiorca.c gmina.c kasa.c monter.c
tests/       test1_awaria.sh ... test5_loto.sh  + check_ipc.sh
docs/        ARCHITECTURE.md PLAN.md  (+ test reports)
Makefile
```

## 8. Known risks
* Too many processes on a weak machine → keep default config ≈ 25–35 processes.
* Races on shm – everything non-trivial goes through the mutex semaphore; use `SEM_UNDO` to avoid stuck locks after crashes.
* Orphaned IPC after a crash → provide `make clean-ipc` (`ipcrm` all of ours) from day 1.
* Don't over-model: packets don't need to conserve physics, just plausibly flow.
