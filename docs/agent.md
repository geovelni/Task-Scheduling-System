# Agentul (`agentd`)

Agentul rulează task-uri trimise de server, pe mașina pe care e pornit.
Așa, serverul poate planifica task-uri care se execută pe alte calculatoare.

## Cum funcționează

1. La task se setează agentul: `./sched add -a 192.168.1.20 ...` sau `./sched edit <id> -a 192.168.1.20`.
2. Când vine momentul, serverul face `fork`. Copilul se conectează prin TCP la agent
   și trimite `RUN <durata_max> <comanda>`.
3. Agentul face `fork` pentru fiecare conexiune, rulează comanda cu `sh -c`, așteaptă
   terminarea și trimite înapoi ce a afișat comanda, apoi `DONE <cod_iesire>`.
4. Copilul serverului scrie output-ul în `output/task_<id>.out` și iese cu același cod.
   Serverul îl tratează exact ca pe un task local: istoric, timeout, alerte.

Dacă agentul nu răspunde, rularea apare ca `FAILED` cu codul 125 și se trimite alertă.

## Protocolul server – agent

| Mesaj | Răspuns |
|---|---|
| `RUN <durata_max> <comanda>` | output-ul comenzii, apoi `DONE <cod_iesire>` |
| `PING` | `OK PONG` |
| orice altceva | `ERR 1 COMANDA_NECUNOSCUTA` |
| `RUN` fără argumente corecte | `ERR 2 ARGUMENTE_INVALIDE` |

## Pornire

Pe calculatorul care va rula task-urile:

```bash
make agentd
./agentd            # portul 9100, sau ./agentd 9101
```

Pe calculatorul cu serverul și clientul:

```bash
./sched add -n la_distanta -t 30 -a 192.168.1.20 "hostname" "* * * * *"
./sched list
./sched history <id>
cat output/task_<id>.out
```

Pentru test pe un singur calculator, agentul se poate porni în alt folder și se
folosește `-a localhost`.

## Conectarea între două calculatoare

- ambele calculatoare în aceeași rețea (de exemplu hotspotul unui telefon)
- mașina virtuală pe rețea **Bridged**, nu NAT
- adresa agentului: `hostname -I`
- firewall: `sudo ufw allow 9100/tcp` pe agent și `sudo ufw allow 9000/tcp` pe server
