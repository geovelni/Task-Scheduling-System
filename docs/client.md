# Clientul (`sched`)

`sched` este interfața în linie de comandă a sistemului. Utilizatorul scrie comenzi
simple, iar clientul le transformă în mesajele din `include/protocol.h`, le trimite
serverului (`schedulerd`) prin TCP și afișează răspunsul ca tabele și rapoarte.

## Ce face fiecare fișier

| Fișier | Rol |
|---|---|
| `src/client/sched.c` | `main`, citirea argumentelor, comenzile (`add`, `edit`, `list` ...), tabele, rapoarte |
| `src/client/client_net.c` | Conexiunea cu serverul: `socket` → `connect` → `write` → citire linii → `close` |
| `include/client.h` | Structura `Response` (răspunsul serverului) și funcțiile de rețea |

Clientul nu folosește SQLite: tot ce știe despre task-uri află de la server.

## Compilare

```bash
make            # construiește și serverul, și clientul
make sched      # doar clientul
```

## Comenzi

| Comandă | Ce trimite la server | Ce face |
|---|---|---|
| `sched add [-n nume] [-t sec] [-a agent] "<comandă>" "<programare>"` | `ADD` (+ `AGENT`) | Adaugă un task |
| `sched edit <id> [-c "<comandă>"] [-s "<programare>"] [-t sec] [-a agent]` | `LIST` + `EDIT` / `AGENT` | Modifică doar câmpurile date |
| `sched del <id>` | `DEL` | Șterge un task |
| `sched list` | `LIST` | Tabel cu toate task-urile |
| `sched history <id>` | `HISTORY` + `LIST` | Rulările unui task + rezumat |
| `sched report [--csv]` | `LIST` + câte un `HISTORY` pentru fiecare task | Raport cu statistici |
| `sched ping` | `PING` | Verifică dacă serverul răspunde |
| `sched raw "<mesaj>"` | mesajul exact | Răspunsul brut (pentru testare, înlocuiește `scripts/send.sh`) |
| `sched help` | — | Ajutor |

**Tipul task-ului se alege singur** după programare:

- `"2026-12-01 10:00"` (o dată) → task `ONCE`
- `"*/5 * * * *"` (expresie cron) → task `REPEAT`

**Valori implicite la `add`:** numele = programul din comandă (`./scripts/ok.sh` → `ok.sh`),
durata maximă = 60 de secunde.

**`edit` modifică doar ce îi dai.** Protocolul cere toate câmpurile la `EDIT`, așa că
clientul ia întâi valorile vechi cu `LIST` și le înlocuiește doar pe cele noi.

**Agent:** `-a local` (implicit) rulează pe server; `-a 192.168.1.20` sau `-a 192.168.1.20:9101`
rulează pe agentul de la acea adresă (portul implicit 9100). Vezi [agent.md](agent.md).

**Alt server:** `sched -H 192.168.1.20 -p 9001 list` sau variabilele de mediu
`SCHED_HOST` / `SCHED_PORT`.

## Exemple

```bash
./sched ping
./sched add "ls -l" "*/5 * * * *"                       # la fiecare 5 minute
./sched add -n ok   -t 30 ./scripts/ok.sh   "* * * * *"
./sched add -n fail -t 30 ./scripts/fail.sh "* * * * *"
./sched add -n slow -t 5  ./scripts/slow.sh "* * * * *"
./sched add -n backup -t 120 "./backup.sh" "2026-12-01 18:00"   # o singură dată
./sched list
./sched edit 2 -s "*/2 * * * *"                         # doar programarea
./sched edit 2 -t 10 -c "./scripts/ok.sh"               # durata și comanda
./sched add -n remote -a 192.168.1.20 "hostname" "* * * * *"   # pe agent
./sched edit 2 -a local                                 # înapoi pe server
./sched history 3
./sched report
./sched report --csv > raport.csv                       # se deschide în Excel
./sched del 1
./sched raw "HELP"
```

## Rapoarte

- `history <id>` arată ultimele rulări (cele mai noi primele): start, durată, cod de
  ieșire și rezultat (`SUCCESS` verde, `FAILED` roșu, `TIMEOUT` mov), apoi un rezumat:
  câte au reușit / eșuat / au depășit durata, rata de succes, durata medie și maximă.
- `report` face același calcul pentru toate task-urile, adună totalurile și listează
  la final task-urile care au avut eșecuri sau depășiri de durată.
- `report --csv` scrie aceleași date în format CSV, ca să poată fi salvate în fișier.

Statisticile folosesc istoricul trimis de server la `HISTORY` (acum ultimele 20 de
rulări ale fiecărui task, `MAX_RUNS` din `src/server/net.c`).

## Erori

Clientul verifică argumentele înainte să trimită ceva (durată numerică, nume fără
spații, programare fără ghilimele). Erorile serverului (`ERR <cod>`) sunt traduse în
mesaje pe înțeles, de exemplu:

```
$ ./sched add "ls" "61 * * * *"
Eroare 8: expresie cron invalida (5 campuri: minut ora zi luna zi_saptamana)
```

Dacă serverul nu e pornit:

```
sched: nu ma pot conecta la localhost:9000 (Connection refused)
       Serverul este pornit? (./schedulerd)
```

Codul de ieșire al lui `sched` este 0 la succes și 1 la eroare, deci poate fi folosit
și din scripturi shell.
