# Serverul (`schedulerd`)

## Ce face fiecare fișier

| Fișier | Rol |
|---|---|
| `src/server/main.c` | Pornește serverul și rulează bucla principală (`select` cu pauză de 1 s) |
| `src/server/net.c` | Socket TCP, citirea comenzilor, răspunsuri `OK` / `ERR`, mesaje nedefinite |
| `src/server/log.c` | Afișare colorată cu dată, oră și nivel (INFO, WARN, ERROR, ALERT) + `server.log` |
| `src/scheduler/scheduler.c` | Găsește task-urile scadente, le pornește, calculează următoarea rulare |
| `src/scheduler/cron_parse.c` | Verifică și interpretează expresiile cron |
| `src/executor/executor.c` | `fork` + `exec`, rulare locală sau la agent, cod de ieșire, timeout, durată anormală |
| `src/db/db.c` | Baza de date SQLite: task-uri, rulări, durata medie |
| `src/notify/notify.c` | Alerte: `alerts.log` + scriptul `scripts/alert.sh` (shell / e-mail) |

## Bucla principală

```
cât timp serverul rulează:
    așteaptă un client maxim 1 secundă (select)
    dacă a venit un client -> citește comanda, răspunde, închide conexiunea
    scheduler_tick()  -> pornește task-urile ajunse la scadență
    executor_check()  -> verifică ce s-a terminat / ce a depășit durata
```

## Protocolul client – server

Clientul se conectează, trimite o singură comandă pe o linie, primește răspunsul,
apoi serverul închide conexiunea.

| Comandă | Răspuns |
|---|---|
| `ADD <ONCE\|REPEAT> <nume> <durata_max> "<programare>" <comanda>` | `OK <id>` |
| `EDIT <id> <durata_max> "<programare>" <comanda>` | `OK` |
| `AGENT <id> <local\|adresa[:port]>` | `OK` |
| `DEL <id>` | `OK` |
| `LIST` | `OK <n>` + n linii `id\|tip\|nume\|programare\|urmatoarea_rulare\|activ\|durata_max\|agent\|comanda` |
| `HISTORY <id>` | `OK <n>` + n linii `id_rulare\|start\|durata\|cod_iesire\|rezultat` |
| `PING` | `OK PONG` |
| `HELP` | `OK <n>` + lista comenzilor |

Erori: `ERR <cod> <NUME>`

| Cod | Nume | Exemplu |
|---|---|---|
| 1 | `COMANDA_NECUNOSCUTA` | `FOO 123` |
| 2 | `ARGUMENTE_INVALIDE` | `DEL abc` |
| 3 | `TASK_INEXISTENT` | `DEL 999` |
| 4 | `EROARE_INTERNA` | baza de date nu răspunde |
| 5 | `TIP_NECUNOSCUT` | `ADD WEEKLY ...` |
| 6 | `DATA_INVALIDA` | `"2026-02-30 10:00"` |
| 7 | `DATA_IN_TRECUT` | task `ONCE` în trecut |
| 8 | `EXPRESIE_CRON_INVALIDA` | `"99 * * * *"` |
| 9 | `AGENT_INVALID` | `AGENT 1 host:99999` |

## Alerte

O alertă se scrie în `alerts.log`, apare cu mov în terminalul serverului și pornește
`scripts/alert.sh <id> <nume> <motiv>`. Scriptul scrie în `alerts_shell.log`, afișează o
notificare pe desktop (dacă există `notify-send`) și trimite e-mail dacă e setată
variabila `ALERT_EMAIL` și e instalat `mail` (`sudo apt-get install mailutils`).

Motive de alertă:
- task-ul a ieșit cu cod diferit de 0
- task-ul a depășit durata maximă și a fost oprit (`TIMEOUT`)
- durată anormală: o rulare reușită a durat de cel puțin 2 ori mai mult decât media
  ultimelor rulări reușite (minim 3 rulări anterioare)
- agentul la care trebuia să ruleze task-ul nu răspunde

## Compilare și pornire

```bash
sudo apt-get install -y libsqlite3-dev
make
./schedulerd                 # sau ./schedulerd 9001 pentru alt port
```

Se creează automat: `scheduler.db`, `server.log`, `alerts.log` și folderul `output/`
(ce afișează fiecare task ajunge în `output/task_<id>.out`).
Serverul se pornește din folderul proiectului. Oprire: `Ctrl + C`.
