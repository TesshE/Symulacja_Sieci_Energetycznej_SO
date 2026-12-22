# Plan: small commits, 22 Dec 2026 → 31 Jan 2027

Legend: **[YOU]** = you write it (agent only explains, reviews, gives hints) · **[AGENT]** = agent writes, you read & understand it · **[PAIR]** = you write the core, agent provides skeleton/tests.
Rule: **one step = one commit** (or two). Commit when it compiles and does one thing. Use messages like `feat(odbiorca): detect power loss via poll timeout`. Never backdate commits – just work a bit each day.
**How each [YOU] step goes (no prior knowledge needed):**
1. Agent tells a short story + analogy of the concept.
2. Agent adds a **Toolbox** section for the step in [TOOLBOX.md](TOOLBOX.md): every function with signature, meaning, tiny example, pitfalls.
3. You do a 5-minute **mini-exercise** in `experiments/`.
4. Agent gives a plain-language **recipe**; you write the real code.
5. Stuck? Ask for **hints** (1: which function, 2: how to call it, 3: the key lines). The full solution is the last resort – and then you retype and explain it.
6. Agent reviews, asks 1–2 "defence" questions, suggests the commit message.
`man` pages are optional extra reading – the Toolbox is meant to be enough.

## Week 1 (22–28 Dec) – foundations & pipes
| # | Who | Commit | Concept you learn |
|---|---|---|---|
| 1 | AGENT | `docs: architecture and plan`, `.gitignore`, README | – |
| 2 | AGENT | `build: Makefile skeleton, dirs, check_ipc/clean-ipc scripts` | make, WSL |
| 3 | YOU | `common: log.c – timestamped logger` | `fopen`, `time`, `vfprintf`, `fflush` |
| 4 | YOU | `common: pakiet.h and pipe demo (parent→child)` (`experiments/pipe_demo.c`) | `pipe`, `fork`, `read/write`, `close` unused ends |
| 5 | YOU | `experiments: FIFO demo with mkfifo, O_NONBLOCK` | `mkfifo`, `open` flags, `EAGAIN` |
| 6 | YOU | `experiments: poll() timeout = "no voltage"` | `poll`, timeouts, no busy waiting |
| 7 | AGENT | `common: util.h, error-handling macros (check/perror+exit)` | – |

## Week 2 (29 Dec–4 Jan) – IPC core & first energy flow
| # | Who | Commit | Concept |
|---|---|---|---|
| 8 | PAIR | `common: config parser (siec_mala.conf)` – agent gives format & `config.h`, you write parsing loop | `fgets`, `sscanf`, `strtok` |
| 9 | YOU | `common/ipc: shared memory create/attach/destroy` | `ftok`, `shmget/shmat/shmctl` |
| 10 | YOU | `common/ipc: semaphore mutex (lock/unlock, SEM_UNDO)` | `semget/semop/semctl` |
| 11 | PAIR | `dyspozytor: create IPC + FIFOs, cleanup on exit` | `atexit`, `IPC_RMID`, `unlink` |
| 12 | YOU | `dyspozytor: fork+exec nodes, waitpid` | `fork`, `execv`, `waitpid`, zombies |
| 13 | YOU | `elektrownia: emit packets per tick` | `nanosleep`, struct write |
| 14 | YOU | `stacja: forward packets (1 in → N out, round-robin)` | `poll` on many fds |
| 15 | YOU | `odbiorca: consume packets, update meter in shm, log` | shm + mutex usage |
| 16 | AGENT | `tests: test0 smoke run – packets reach odbiorca, ipcs clean` | shell scripting |
| 17 | YOU | `dyspozytor: SIGINT/SIGTERM graceful shutdown` | `sigaction`, `sig_atomic_t` |

## Week 3 (5–11 Jan) – faults, dispatcher, monters
| # | Who | Commit | Concept |
|---|---|---|---|
| 18 | YOU | `stacja/elektrownia: random fault state in shm` | `rand_r`, shm flags |
| 19 | YOU | `odbiorca: detect outage after T_BRAK, log loss/restore` | poll timeout |
| 20 | PAIR | `msg queue: report queue odbiorca→dyspozytor` (agent: structs; you: send/recv) | `msgget/msgsnd/msgrcv` |
| 21 | YOU | `dyspozytor: correlate reports → faulty node` (algorithm ARCH §5; agent reviews on paper first) | trees, recursion |
| 22 | PAIR | `monter: job queue with priorities` | `msgrcv` negative mtype |
| 23 | YOU | `monter + LOTO semaphore: repair a node` | semaphore per resource |
| 24 | AGENT | `tests: test1 (radial fault) + test5 (LOTO, ipcs)` | |

## Week 4 (12–18 Jan) – billing, signals, street lights, ring
| # | Who | Commit | Concept |
|---|---|---|---|
| 25 | PAIR | `kasa: SIGUSR1 → read meters, send bills` | signals between processes, `kill` |
| 26 | YOU | `odbiorca: pay bills (random delay/skip)` | msg queue 2-way, `mtype` addressing |
| 27 | YOU | `kasa→monter: disconnect/reconnect debtors` | reuse of job queue |
| 28 | YOU | `gmina: street-lamp pthreads in series` | `pthread_create/join`, mutex |
| 29 | AGENT | `tests: test3 (billing), test4 (lamps)` | |
| 30 | PAIR | `ring topology: open-point flag, dispatcher switching` | state in shm |
| 31 | AGENT | `config: siec_pierscien.conf + test1 ring part` | |

## Week 5 (19–25 Jan) – weather, blackout, polish
| # | Who | Commit | Concept |
|---|---|---|---|
| 32 | YOU | `oze: weather-dependent output, SIGUSR2 handler` | |
| 33 | PAIR | `stacja: limit distribution when input deficit (blackout)` | |
| 34 | AGENT | `tests: test2 (deficit/blackout)` | |
| 35 | AGENT | `dyspozytor: final report` + `siec_pelna.conf` | |
| 36 | YOU | `fix:` commits from testing (valgrind/`-fsanitize`, `ipcs`) | debugging |

## Week 6 (26–31 Jan) – buffer
| # | Who | Commit |
|---|---|---|
| 37 | AGENT | `docs: test reports with real output, README (build/run)` |
| 38 | YOU | Defence prep: draw process/IPC diagram yourself, rehearse 5 questions (below) |
| 39 | – | Spare days for slippage. **Do not plan new features here.**|

## Likely defence questions
1. Why FIFO vs pipe? 2. Why `O_NONBLOCK` + `poll`? 3. What do the semaphores protect (mutex vs LOTO)? 4. How does dispatcher find the faulty element? 5. How do you guarantee no IPC leftovers? Also: why `SEM_UNDO`, what is a zombie, why `PIPE_BUF` atomicity matters.

## Minimum viable subset (if time runs short)
Steps 1–19, 20–24 (faults+dispatcher+monter+LOTO), 25–27 (billing). Drop in this order: ring (30), OZE weather (32), blackout (33).
