# Task Scheduling System

Sistem de planificare și execuție automată a sarcinilor, similar cu `cron`,
dar cu funcționalități extinse. Permite definirea, programarea și monitorizarea
execuției unor comenzi la momente de timp prestabilite, local sau pe alte mașini (agenți).

## Cerințe

1. **Definirea sarcinilor** – utilizatorul poate crea, edita și șterge task-uri.
2. **Planificator** – un proces central care menține calendarul sarcinilor și
   declanșează execuția la momentul potrivit.
3. **Executor** – rulează efectiv task-urile, local sau distribuit (prin agenți).
4. **Monitorizare și raportare** – salvează istoricul execuțiilor (start, durată,
   rezultat, cod de ieșire) și permite interogarea lui.
5. **Notificări** – alerte (e-mail / log / shell) în caz de eșec sau durată anormală.
6. **Persistență** – task-urile și rezultatele sunt stocate într-o bază de date locală.
7. **Arhitectură client–server** – clientul comunică cu serverul prin socketi TCP.
8. **Mesaje nedefinite** – serverul și agentul răspund cu cod de eroare la comenzi
   necunoscute sau invalide, fără să se oprească.
9. **Tratarea erorilor** – apelurile de sistem sunt verificate, erorile sunt raportate clar.
10. **Afișare specială** – log colorat cu dată, oră și nivel pe server și agent,
    tabele și mesaje colorate pe client.
11. **Tipul task-ului** – `ONCE` (o singură dată, la o dată fixă) sau `REPEAT`
    (periodic, după o expresie cron).

## Componente

| Program | Rol |
|---|---|
| `schedulerd` | Serverul: planificator, executor, bază de date, alerte (port 9000) |
| `sched` | Clientul în linie de comandă: comenzi, tabele, rapoarte |
| `agentd` | Agentul: rulează task-uri trimise de server pe altă mașină (port 9100) |

## Echipă

| Membru  | Responsabilități |
|---------|------------------|
| Geo Velniceri | Server, planificator, executor (local și prin agenți), agent, detectarea alertelor |
| Rareș Ungureanu | Bază de date, client CLI, rapoarte, notificări |

## Tehnologii

- C, Linux (Ubuntu)
- SQLite pentru persistență
- Socketi TCP, `fork` / `exec` / `waitpid`, semnale
- Make pentru compilare

## Compilare și rulare

```bash
sudo apt-get install -y build-essential libsqlite3-dev
make
./schedulerd                                           # terminalul 1
./sched add -n ok -t 30 ./scripts/ok.sh "* * * * *"    # terminalul 2
./sched list
```

Pentru rularea pe alt calculator: pe acel calculator `./agentd`, apoi
`./sched add -a 192.168.1.20 "hostname" "* * * * *"`.

Detalii: [docs/server.md](docs/server.md), [docs/client.md](docs/client.md),
[docs/agent.md](docs/agent.md).
