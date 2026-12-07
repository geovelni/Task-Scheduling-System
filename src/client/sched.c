/*
 * sched - clientul in linie de comanda (partea lui Rares).
 *
 * Primeste comenzi simple de la utilizator (add, edit, del, list, history,
 * report ...), le transforma in mesaje din protocolul descris in protocol.h,
 * le trimite serverului (schedulerd) si afiseaza raspunsul sub forma de
 * tabele, rezumate si rapoarte.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include "client.h"
#include "protocol.h"
#include "log.h"            /* doar pentru codurile de culoare (ROSU, VERDE, ...) */

#define DEFAULT_DURATION 60 /* durata maxima implicita a unui task, in secunde */
#define MAX_TASKS        MAX_LINES

/* Un task, asa cum vine intr-o linie din LIST:
 * id|tip|nume|programare|urmatoarea_rulare|activ|durata_max|comanda */
typedef struct {
    int  id;
    char type[8];
    char name[64];
    char schedule[64];
    char next_run[32];
    int  active;
    int  max_duration;
    char command[256];
} TaskRow;

/* O rulare, asa cum vine intr-o linie din HISTORY:
 * id_rulare|start|durata|cod_iesire|rezultat */
typedef struct {
    int  id;
    char start[32];
    int  duration;
    int  exit_code;
    char result[16];
} RunRow;

/* Statistici pentru o lista de rulari (folosite la history si report) */
typedef struct {
    int total, success, failed, timeout;
    int sum_duration, max_duration;
} Stats;

/* ======================= Culori ======================= */

/* Culorile se folosesc doar cand scriem in terminal (nu intr-un fisier) */
static int use_colors = 0;

static const char *color(const char *code)
{
    return use_colors ? code : "";
}

static const char *result_color(const char *result)
{
    if (strcmp(result, "SUCCESS") == 0) return color(VERDE);
    if (strcmp(result, "TIMEOUT") == 0) return color(MOV);
    return color(ROSU);
}

/* ======================= Ajutor ======================= */

static void usage(FILE *out)
{
    fprintf(out,
        "Utilizare: sched [-H host] [-p port] <comanda> [argumente]\n"
        "\n"
        "Comenzi:\n"
        "  add [-n nume] [-t sec] \"<comanda>\" \"<programare>\"    adauga un task\n"
        "  edit <id> [-c \"<comanda>\"] [-s \"<programare>\"] [-t sec]\n"
        "                                    modifica doar ce ii dai\n"
        "  del <id>                          sterge un task\n"
        "  list                              toate task-urile, sub forma de tabel\n"
        "  history <id>                      rularile unui task + rezumat\n"
        "  report [--csv]                    raport cu statistici pentru toate task-urile\n"
        "  ping                              verifica daca serverul raspunde\n"
        "  raw \"<mesaj>\"                     trimite un mesaj direct din protocol\n"
        "  help                              afiseaza acest mesaj\n"
        "\n"
        "Programarea decide tipul task-ului:\n"
        "  \"YYYY-MM-DD HH:MM\"  -> ONCE   (o singura data), ex: \"2026-12-01 10:00\"\n"
        "  expresie cron      -> REPEAT (periodic),       ex: \"*/5 * * * *\"  la 5 minute\n"
        "                                                     \"30 8 * * *\"   zilnic la 08:30\n"
        "\n"
        "Optiuni:\n"
        "  -n nume   numele task-ului (implicit: numele programului din comanda)\n"
        "  -t sec    durata maxima; peste ea task-ul e oprit (implicit %d s)\n"
        "  -H host   adresa serverului (implicit localhost sau $SCHED_HOST)\n"
        "  -p port   portul serverului (implicit %d sau $SCHED_PORT)\n"
        "\n"
        "Exemple:\n"
        "  ./sched add \"ls -l\" \"*/5 * * * *\"\n"
        "  ./sched add -n backup -t 120 \"./backup.sh\" \"2026-12-01 18:00\"\n"
        "  ./sched edit 3 -s \"0 * * * *\"\n"
        "  ./sched history 3\n"
        "  ./sched report --csv > raport.csv\n",
        DEFAULT_DURATION, SERVER_PORT);
}

/* ======================= Verificari ale argumentelor ======================= */

/* Transforma un text intr-un numar intreg > 0. Intoarce -1 daca nu e valid. */
static int parse_positive(const char *s)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || v <= 0 || v > 1000000)
        return -1;
    return (int)v;
}

static int parse_duration(const char *s)
{
    int v = parse_positive(s);
    if (v < 0)
        fprintf(stderr, "sched: durata maxima (-t) trebuie sa fie un numar de secunde > 0\n");
    return v;
}

/* Pentru optiunile de forma "-x valoare": intoarce valoarea si trece peste ea */
static const char *option_value(int argc, char **argv, int *i)
{
    if (*i + 1 >= argc) {
        fprintf(stderr, "sched: optiunea %s are nevoie de o valoare\n", argv[*i]);
        return NULL;
    }
    (*i)++;
    return argv[*i];
}

/* Numele nu poate avea spatii (serverul il citeste cu %63s) */
static int check_name(const char *name)
{
    int ok = name[0] != '\0' && strlen(name) <= 63;
    for (int i = 0; name[i] != '\0'; i++)
        if (!isalnum((unsigned char)name[i]) && strchr("_-.", name[i]) == NULL)
            ok = 0;                                   /* caracter interzis */

    if (!ok)
        fprintf(stderr, "sched: numele trebuie sa aiba 1-63 caractere: litere, cifre, _ - .\n");
    return ok;
}

/* Programarea e trimisa intre ghilimele, deci nu are voie sa contina ghilimele */
static int check_schedule(const char *s)
{
    if (s[0] == '\0' || strlen(s) > 63 || strchr(s, '"') != NULL) {
        fprintf(stderr, "sched: programarea trebuie sa aiba 1-63 caractere, fara ghilimele\n");
        return 0;
    }
    return 1;
}

/* Comanda e restul liniei, deci nu are voie sa contina Enter */
static int check_command(const char *c)
{
    if (c[0] == '\0' || strlen(c) > 255 || strpbrk(c, "\r\n") != NULL) {
        fprintf(stderr, "sched: comanda trebuie sa aiba 1-255 caractere, pe un singur rand\n");
        return 0;
    }
    return 1;
}

/* "2026-12-01 10:00" -> task ONCE; orice altceva e tratat ca expresie cron */
static int looks_like_date(const char *s)
{
    int year, month, day, hour, minute;
    char extra;
    return sscanf(s, "%d-%d-%d %d:%d%c", &year, &month, &day, &hour, &minute, &extra) == 5;
}

/* Numele implicit: programul din comanda, fara cale ("./scripts/ok.sh -v" -> "ok.sh") */
static void name_from_command(const char *command, char *name, int size)
{
    char first[256];
    int n = 0;

    if (sscanf(command, "%255s", first) == 1) {
        char *base = strrchr(first, '/');
        base = (base != NULL) ? base + 1 : first;

        for (int i = 0; base[i] != '\0' && n < size - 1 && n < 32; i++)
            if (isalnum((unsigned char)base[i]) || strchr("_-.", base[i]) != NULL)
                name[n++] = base[i];
    }
    name[n] = '\0';

    if (n == 0)
        snprintf(name, size, "task");
}

/* ======================= Comunicarea cu serverul ======================= */

/* Trimite o comanda. Daca serverul raspunde cu ERR, afiseaza eroarea.
 * Intoarce 0 doar daca raspunsul este OK. */
static int request(const char *command, Response *r)
{
    if (client_send(command, r) != 0)
        return -1;

    if (!r->ok) {
        fprintf(stderr, "%sEroare %d:%s %s\n", color(ROSU BOLD), r->err_code, color(RESET),
                client_error_text(r->err_code));
        return -1;
    }
    return 0;
}

static int parse_task(const char *line, TaskRow *t)
{
    return sscanf(line, "%d|%7[^|]|%63[^|]|%63[^|]|%31[^|]|%d|%d|%255[^\n]",
                  &t->id, t->type, t->name, t->schedule, t->next_run,
                  &t->active, &t->max_duration, t->command) == 8;
}

static int parse_run(const char *line, RunRow *r)
{
    return sscanf(line, "%d|%31[^|]|%d|%d|%15s",
                  &r->id, r->start, &r->duration, &r->exit_code, r->result) == 5;
}

/* Cere toate task-urile (LIST). Intoarce cate sunt sau -1. */
static int get_tasks(TaskRow *list, int max)
{
    static Response r;
    if (request("LIST", &r) != 0)
        return -1;

    int n = 0;
    for (int i = 0; i < r.count && n < max; i++)
        if (parse_task(r.lines[i], &list[n]))
            n++;
    return n;
}

/* Cauta un task dupa id. Intoarce 0 = gasit, 1 = nu exista, -1 = eroare. */
static int find_task(int id, TaskRow *t)
{
    static TaskRow list[MAX_TASKS];
    int n = get_tasks(list, MAX_TASKS);
    if (n < 0)
        return -1;

    for (int i = 0; i < n; i++) {
        if (list[i].id == id) {
            *t = list[i];
            return 0;
        }
    }
    return 1;
}

/* Cere istoricul unui task (HISTORY). Cele mai noi rulari vin primele.
 * Intoarce cate rulari sunt sau -1. */
static int get_runs(int task_id, RunRow *list, int max)
{
    static Response r;
    char line[64];
    snprintf(line, sizeof(line), "HISTORY %d", task_id);
    if (request(line, &r) != 0)
        return -1;

    int n = 0;
    for (int i = 0; i < r.count && n < max; i++)
        if (parse_run(r.lines[i], &list[n]))
            n++;
    return n;
}

/* ======================= Statistici ======================= */

static Stats compute_stats(const RunRow *runs, int n)
{
    Stats s = {0};
    for (int i = 0; i < n; i++) {
        s.total++;
        if (strcmp(runs[i].result, "SUCCESS") == 0)
            s.success++;
        else if (strcmp(runs[i].result, "TIMEOUT") == 0)
            s.timeout++;
        else
            s.failed++;

        s.sum_duration += runs[i].duration;
        if (runs[i].duration > s.max_duration)
            s.max_duration = runs[i].duration;
    }
    return s;
}

/* "75%" sau "-" daca task-ul nu a rulat niciodata */
static void format_rate(const Stats *s, char *buf, int size)
{
    if (s->total == 0)
        snprintf(buf, size, "-");
    else
        snprintf(buf, size, "%d%%", 100 * s->success / s->total);
}

/* "2.5 s" sau "-" */
static void format_avg(const Stats *s, char *buf, int size)
{
    if (s->total == 0)
        snprintf(buf, size, "-");
    else
        snprintf(buf, size, "%.1f s", (double)s->sum_duration / s->total);
}

/* ======================= Comenzile ======================= */

/* sched add [-n nume] [-t sec] "<comanda>" "<programare>" */
static int cmd_add(int argc, char **argv)
{
    char name[64] = "";
    int duration = DEFAULT_DURATION;
    const char *command = NULL, *schedule = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0) {
            const char *v = option_value(argc, argv, &i);
            if (v == NULL || !check_name(v))
                return 1;
            snprintf(name, sizeof(name), "%s", v);
        } else if (strcmp(argv[i], "-t") == 0) {
            const char *v = option_value(argc, argv, &i);
            if (v == NULL || (duration = parse_duration(v)) < 0)
                return 1;
        } else if (command == NULL) {
            command = argv[i];
        } else if (schedule == NULL) {
            schedule = argv[i];
        } else {
            fprintf(stderr, "sched: prea multe argumente "
                            "(pune comanda si programarea intre ghilimele)\n");
            return 1;
        }
    }

    if (command == NULL || schedule == NULL) {
        fprintf(stderr, "Utilizare: sched add [-n nume] [-t sec] \"<comanda>\" \"<programare>\"\n");
        return 1;
    }
    if (!check_command(command) || !check_schedule(schedule))
        return 1;
    if (name[0] == '\0')
        name_from_command(command, name, sizeof(name));

    const char *type = looks_like_date(schedule) ? "ONCE" : "REPEAT";

    /* ADD <ONCE|REPEAT> <nume> <durata_max_sec> "<programare>" <comanda> */
    char line[1024];
    snprintf(line, sizeof(line), "ADD %s %s %d \"%s\" %s", type, name, duration, schedule, command);

    static Response r;
    if (request(line, &r) != 0)
        return 1;

    int id = atoi(r.head);
    printf("%sTask adaugat%s: id %d, nume \"%s\", tip %s, durata maxima %d s\n",
           color(VERDE BOLD), color(RESET), id, name, type, duration);

    TaskRow t;
    if (find_task(id, &t) == 0)
        printf("Prima rulare: %s\n", t.next_run);
    return 0;
}

/* sched edit <id> [-c "<comanda>"] [-s "<programare>"] [-t sec] */
static int cmd_edit(int argc, char **argv)
{
    int id = (argc >= 1) ? parse_positive(argv[0]) : -1;
    if (id < 0) {
        fprintf(stderr, "Utilizare: sched edit <id> [-c \"<comanda>\"] [-s \"<programare>\"] [-t sec]\n");
        return 1;
    }

    const char *new_command = NULL, *new_schedule = NULL;
    int new_duration = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0) {
            if ((new_command = option_value(argc, argv, &i)) == NULL)
                return 1;
        } else if (strcmp(argv[i], "-s") == 0) {
            if ((new_schedule = option_value(argc, argv, &i)) == NULL)
                return 1;
        } else if (strcmp(argv[i], "-t") == 0) {
            const char *v = option_value(argc, argv, &i);
            if (v == NULL || (new_duration = parse_duration(v)) < 0)
                return 1;
        } else {
            fprintf(stderr, "sched: argument necunoscut \"%s\" (foloseste -c, -s sau -t)\n", argv[i]);
            return 1;
        }
    }

    if (new_command == NULL && new_schedule == NULL && new_duration == 0) {
        fprintf(stderr, "sched: spune ce modifici: -c comanda, -s programare, -t durata\n");
        return 1;
    }

    /* Protocolul cere toate campurile la EDIT, asa ca le luam pe cele
     * vechi de la server si le inlocuim doar pe cele date de utilizator. */
    TaskRow t;
    int found = find_task(id, &t);
    if (found == 1)
        fprintf(stderr, "%sEroare:%s nu exista niciun task cu id-ul %d\n",
                color(ROSU BOLD), color(RESET), id);
    if (found != 0)
        return 1;

    const char *command  = (new_command  != NULL) ? new_command  : t.command;
    const char *schedule = (new_schedule != NULL) ? new_schedule : t.schedule;
    int duration         = (new_duration != 0)    ? new_duration : t.max_duration;
    if (!check_command(command) || !check_schedule(schedule))
        return 1;

    /* EDIT <id> <durata_max_sec> "<programare>" <comanda> */
    char line[1024];
    snprintf(line, sizeof(line), "EDIT %d %d \"%s\" %s", id, duration, schedule, command);

    static Response r;
    if (request(line, &r) != 0) {
        int is_once = strcmp(t.type, "ONCE") == 0;
        if (!r.ok && r.err_code == ERR_DATE_IN_PAST && new_schedule == NULL)
            fprintf(stderr, "Task-ul %d a avut data %s, care a trecut; "
                            "da o data noua cu -s \"YYYY-MM-DD HH:MM\"\n", id, t.schedule);
        else if (!r.ok && (r.err_code == ERR_INVALID_DATE || r.err_code == ERR_INVALID_CRON))
            fprintf(stderr, "Task-ul %d este de tip %s, deci programarea trebuie sa fie %s\n",
                    id, t.type, is_once ? "o data \"YYYY-MM-DD HH:MM\"" : "o expresie cron");
        return 1;
    }

    printf("%sTask %d modificat%s\n", color(VERDE BOLD), id, color(RESET));
    if (find_task(id, &t) == 0)
        printf("Urmatoarea rulare: %s\n", t.next_run);
    return 0;
}

/* Pentru comenzile care primesc doar un id (del, history) */
static int single_id(int argc, char **argv, const char *usage_text)
{
    int id = (argc == 1) ? parse_positive(argv[0]) : -1;
    if (id < 0)
        fprintf(stderr, "Utilizare: %s\n", usage_text);
    return id;
}

/* sched del <id> */
static int cmd_del(int argc, char **argv)
{
    int id = single_id(argc, argv, "sched del <id>");
    if (id < 0)
        return 1;

    char line[64];
    snprintf(line, sizeof(line), "DEL %d", id);

    static Response r;
    if (request(line, &r) != 0)
        return 1;

    printf("%sTask %d sters%s\n", color(VERDE BOLD), id, color(RESET));
    return 0;
}

/* sched list */
static int cmd_list(void)
{
    static TaskRow list[MAX_TASKS];
    int n = get_tasks(list, MAX_TASKS);
    if (n < 0)
        return 1;

    if (n == 0) {
        printf("Nu exista niciun task. Adauga unul cu: sched add \"<comanda>\" \"<programare>\"\n");
        return 0;
    }

    printf("%s%-4s %-6s %-14s %-16s %-19s %-5s %6s  %s%s\n", color(BOLD),
           "ID", "TIP", "NUME", "PROGRAMARE", "URMATOAREA RULARE", "ACTIV", "MAX", "COMANDA",
           color(RESET));

    int active = 0;
    for (int i = 0; i < n; i++) {
        TaskRow *t = &list[i];
        active += t->active;
        printf("%-4d %-6s %-14.14s %-16.16s %-19s %s%-5s%s %5ds  %s\n",
               t->id, t->type, t->name, t->schedule, t->next_run,
               t->active ? color(VERDE) : color(GRI), t->active ? "da" : "nu", color(RESET),
               t->max_duration, t->command);
    }

    printf("\nTotal: %d task-uri, %d active\n", n, active);
    return 0;
}

/* sched history <id> */
static int cmd_history(int argc, char **argv)
{
    int id = single_id(argc, argv, "sched history <id>");
    if (id < 0)
        return 1;

    static RunRow runs[MAX_LINES];
    int n = get_runs(id, runs, MAX_LINES);
    if (n < 0)
        return 1;

    TaskRow t;
    if (find_task(id, &t) == 0)
        printf("%sIstoric task %d (%s): %s%s\n", color(BOLD), id, t.name, t.command, color(RESET));

    if (n == 0) {
        printf("Task-ul nu a rulat inca.\n");
        return 0;
    }

    printf("Ultimele %d rulari, cele mai noi primele:\n\n", n);
    printf("%s%-7s %-19s %8s %5s  %s%s\n", color(BOLD),
           "RULARE", "START", "DURATA", "COD", "REZULTAT", color(RESET));

    for (int i = 0; i < n; i++)
        printf("%-7d %-19s %6d s %5d  %s%s%s\n", runs[i].id, runs[i].start, runs[i].duration,
               runs[i].exit_code, result_color(runs[i].result), runs[i].result, color(RESET));

    Stats s = compute_stats(runs, n);
    char rate[16], avg[16];
    format_rate(&s, rate, sizeof(rate));
    format_avg(&s, avg, sizeof(avg));

    printf("\nRezumat: %s%d reusite%s, %s%d esuate%s, %s%d oprite (timeout)%s\n",
           color(VERDE), s.success, color(RESET), color(ROSU), s.failed, color(RESET),
           color(MOV), s.timeout, color(RESET));
    printf("Rata de succes %s, durata medie %s, durata maxima %d s\n", rate, avg, s.max_duration);
    return 0;
}

/* Scrie un text in CSV, intre ghilimele (ghilimelele din text se dubleaza) */
static void csv_text(const char *s)
{
    putchar('"');
    for (; *s != '\0'; s++) {
        if (*s == '"')
            putchar('"');
        putchar(*s);
    }
    putchar('"');
}

/* sched report [--csv]
 * Pentru fiecare task cere istoricul (HISTORY) si calculeaza statistici. */
static int cmd_report(int argc, char **argv)
{
    int csv = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--csv") == 0) {
            csv = 1;
        } else {
            fprintf(stderr, "Utilizare: sched report [--csv]\n");
            return 1;
        }
    }

    static TaskRow tasks[MAX_TASKS];
    static Stats   stats[MAX_TASKS];
    static RunRow  runs[MAX_LINES];

    int n = get_tasks(tasks, MAX_TASKS);
    if (n < 0)
        return 1;

    char now[32];
    time_t t_now = time(NULL);
    strftime(now, sizeof(now), "%Y-%m-%d %H:%M:%S", localtime(&t_now));

    if (csv) {
        printf("id,nume,tip,programare,activ,rulari,reusite,esuate,timeout,"
               "rata_succes,durata_medie,durata_maxima,ultima_rulare,ultimul_rezultat\n");
    } else {
        printf("%s========== RAPORT EXECUTII - %s ==========%s\n\n", color(BOLD), now, color(RESET));
        printf("%s%-4s %-14s %6s %7s %6s %7s %7s %8s  %-19s  %s%s\n", color(BOLD),
               "ID", "NUME", "RULARI", "REUSITE", "ESUATE", "TIMEOUT", "SUCCES", "MEDIE",
               "ULTIMA RULARE", "REZULTAT", color(RESET));
    }

    Stats total = {0};
    int active = 0;

    for (int i = 0; i < n; i++) {
        TaskRow *t = &tasks[i];
        int k = get_runs(t->id, runs, MAX_LINES);
        if (k < 0)
            k = 0;

        Stats s = compute_stats(runs, k);
        stats[i] = s;

        /* Rularile vin de la cea mai noua la cea mai veche */
        const char *last_start  = (k > 0) ? runs[0].start  : "-";
        const char *last_result = (k > 0) ? runs[0].result : "-";

        char rate[16], avg[16];
        format_rate(&s, rate, sizeof(rate));
        format_avg(&s, avg, sizeof(avg));

        if (csv) {
            printf("%d,", t->id);
            csv_text(t->name);
            printf(",%s,", t->type);
            csv_text(t->schedule);
            printf(",%d,%d,%d,%d,%d,%s,%s,%d,%s,%s\n", t->active, s.total, s.success, s.failed,
                   s.timeout, rate, avg, s.max_duration, last_start, last_result);
        } else {
            printf("%-4d %-14.14s %6d %7d %6d %7d %7s %8s  %-19s  %s%s%s\n",
                   t->id, t->name, s.total, s.success, s.failed, s.timeout, rate, avg,
                   last_start, (k > 0) ? result_color(last_result) : "", last_result, color(RESET));
        }

        active             += t->active;
        total.total        += s.total;
        total.success      += s.success;
        total.failed       += s.failed;
        total.timeout      += s.timeout;
        total.sum_duration += s.sum_duration;
    }

    if (csv)
        return 0;

    char rate[16];
    format_rate(&total, rate, sizeof(rate));
    printf("\nTotal: %d task-uri (%d active), %d rulari: %d reusite, %d esuate, %d timeout"
           " - rata de succes %s\n",
           n, active, total.total, total.success, total.failed, total.timeout, rate);

    /* Task-urile care au avut probleme, ca sa se vada imediat */
    int problems = 0;
    for (int i = 0; i < n; i++) {
        if (stats[i].failed + stats[i].timeout == 0)
            continue;
        if (problems++ == 0)
            printf("\n%sAtentie la:%s\n", color(ROSU BOLD), color(RESET));
        printf("  - task %d (%s): %d esuari, %d depasiri de durata\n",
               tasks[i].id, tasks[i].name, stats[i].failed, stats[i].timeout);
    }
    if (problems == 0 && total.total > 0)
        printf("\n%sToate rularile au reusit.%s\n", color(VERDE), color(RESET));

    printf("\n(statisticile folosesc istoricul trimis de server la HISTORY)\n");
    return 0;
}

/* sched ping */
static int cmd_ping(void)
{
    static Response r;
    if (request("PING", &r) != 0)
        return 1;
    printf("%sServerul de la %s raspunde:%s %s\n",
           color(VERDE BOLD), client_server(), color(RESET), r.head);
    return 0;
}

/* sched raw "<mesaj>" - trimite exact mesajul si afiseaza raspunsul brut */
static int cmd_raw(int argc, char **argv)
{
    if (argc != 1) {
        fprintf(stderr, "Utilizare: sched raw \"<mesaj>\"     ex: sched raw \"HELP\"\n");
        return 1;
    }

    static Response r;
    if (client_send(argv[0], &r) != 0)
        return 1;

    if (r.ok)
        printf("OK%s%s\n", r.head[0] != '\0' ? " " : "", r.head);
    else
        printf("ERR %d %s\n", r.err_code, r.head);

    for (int i = 0; i < r.count; i++)
        printf("%s\n", r.lines[i]);
    return r.ok ? 0 : 1;
}

/* ======================= main ======================= */

int main(int argc, char *argv[])
{
    use_colors = isatty(STDOUT_FILENO) && getenv("NO_COLOR") == NULL;

    /* Serverul: implicit localhost:9000, se poate schimba din variabile de mediu */
    const char *host = getenv("SCHED_HOST");
    int port = (getenv("SCHED_PORT") != NULL) ? atoi(getenv("SCHED_PORT")) : SERVER_PORT;

    /* Optiunile generale, puse inaintea comenzii: -H host, -p port */
    int i = 1;
    while (i < argc && argv[i][0] == '-') {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        } else if (strcmp(argv[i], "-H") == 0 && i + 1 < argc) {
            host = argv[i + 1];
            i += 2;
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            port = parse_positive(argv[i + 1]);
            if (port < 0 || port > 65535) {
                fprintf(stderr, "sched: port invalid \"%s\"\n", argv[i + 1]);
                return 1;
            }
            i += 2;
        } else {
            fprintf(stderr, "sched: optiune necunoscuta \"%s\"\n\n", argv[i]);
            usage(stderr);
            return 1;
        }
    }

    if (i >= argc) {
        usage(stderr);
        return 1;
    }

    client_set_server(host, port);

    const char *cmd = argv[i];
    int    sub_argc = argc - i - 1;     /* argumentele de dupa numele comenzii */
    char **sub_argv = argv + i + 1;

    if      (strcmp(cmd, "add") == 0)     return cmd_add(sub_argc, sub_argv);
    else if (strcmp(cmd, "edit") == 0)    return cmd_edit(sub_argc, sub_argv);
    else if (strcmp(cmd, "del") == 0)     return cmd_del(sub_argc, sub_argv);
    else if (strcmp(cmd, "list") == 0)    return cmd_list();
    else if (strcmp(cmd, "history") == 0) return cmd_history(sub_argc, sub_argv);
    else if (strcmp(cmd, "report") == 0)  return cmd_report(sub_argc, sub_argv);
    else if (strcmp(cmd, "ping") == 0)    return cmd_ping();
    else if (strcmp(cmd, "raw") == 0)     return cmd_raw(sub_argc, sub_argv);
    else if (strcmp(cmd, "help") == 0) {
        usage(stdout);
        return 0;
    }

    fprintf(stderr, "sched: comanda necunoscuta \"%s\"\n\n", cmd);
    usage(stderr);
    return 1;
}
