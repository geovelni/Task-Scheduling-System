#ifndef CLIENT_H
#define CLIENT_H

/*
 * Partea de retea a clientului `sched` (Rares).
 * Clientul deschide o conexiune TCP, trimite O comanda din protocol.h,
 * citeste tot raspunsul pana cand serverul inchide conexiunea.
 */

#define MAX_LINES 128     /* serverul trimite maxim 100 de task-uri la LIST */
#define LINE_LEN  512     /* o linie din LIST are cel mult ~440 de caractere */

/* Raspunsul primit de la server */
typedef struct {
    int  ok;                          /* 1 = "OK ...", 0 = "ERR ..." */
    int  err_code;                    /* codul ERR_... din protocol.h (daca ok == 0) */
    char head[LINE_LEN];              /* restul primei linii: "PONG", "3", "TASK_INEXISTENT" */
    int  count;                       /* cate linii au venit dupa prima */
    char lines[MAX_LINES][LINE_LEN];  /* liniile din LIST / HISTORY / HELP */
} Response;

/* Unde se conecteaza clientul (implicit localhost:9000). */
void client_set_server(const char *host, int port);

/* Intoarce "host:port", pentru mesaje. */
const char *client_server(void);

/* Trimite comanda si completeaza raspunsul.
 * Intoarce 0 daca a primit un raspuns (OK sau ERR),
 * -1 daca nu a putut vorbi cu serverul (mesajul e deja afisat). */
int client_send(const char *command, Response *r);

/* Explicatia (in romana) pentru un cod de eroare din protocol.h */
const char *client_error_text(int code);

#endif
