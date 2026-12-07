/*
 * Comunicarea clientului cu serverul (partea lui Rares).
 * Pentru fiecare comanda: socket -> connect -> write -> citire linii -> close.
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "client.h"
#include "protocol.h"

static char server_host[128] = "localhost";
static int  server_port      = SERVER_PORT;

void client_set_server(const char *host, int port)
{
    if (host != NULL && host[0] != '\0')
        snprintf(server_host, sizeof(server_host), "%s", host);
    if (port > 0)
        server_port = port;
}

const char *client_server(void)
{
    static char text[160];
    snprintf(text, sizeof(text), "%s:%d", server_host, server_port);
    return text;
}

/* Deschide conexiunea TCP catre server. Intoarce descriptorul sau -1. */
static int connect_to_server(void)
{
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", server_port);

    /* getaddrinfo transforma "localhost" sau "192.168.1.10" intr-o adresa */
    struct addrinfo hints = {0}, *addr;
    hints.ai_family   = AF_INET;          /* serverul asculta pe IPv4 */
    hints.ai_socktype = SOCK_STREAM;      /* TCP */

    int err = getaddrinfo(server_host, port_text, &hints, &addr);
    if (err != 0) {
        fprintf(stderr, "sched: nu gasesc serverul \"%s\": %s\n", server_host, gai_strerror(err));
        return -1;
    }

    int fd = socket(addr->ai_family, addr->ai_socktype, addr->ai_protocol);
    if (fd < 0 || connect(fd, addr->ai_addr, addr->ai_addrlen) < 0) {
        int saved = errno;                /* close/freeaddrinfo pot schimba errno */
        if (fd >= 0)
            close(fd);
        freeaddrinfo(addr);
        fprintf(stderr, "sched: nu ma pot conecta la %s (%s)\n"
                        "       Serverul este pornit? (./schedulerd)\n",
                client_server(), strerror(saved));
        return -1;
    }

    freeaddrinfo(addr);
    return fd;
}

int client_send(const char *command, Response *r)
{
    memset(r, 0, sizeof(*r));

    int fd = connect_to_server();
    if (fd < 0)
        return -1;

    /* Nu asteptam la nesfarsit dupa un server blocat */
    struct timeval timeout = { 5, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    /* Serverul citeste comanda dintr-un singur read(), asa ca o trimitem
     * dintr-o bucata, cu '\n' la final. */
    char line[1024];
    int len = snprintf(line, sizeof(line), "%s\n", command);
    if (len >= (int)sizeof(line)) {
        fprintf(stderr, "sched: comanda este prea lunga\n");
        close(fd);
        return -1;
    }
    if (write(fd, line, len) != len) {
        perror("sched: write");
        close(fd);
        return -1;
    }

    /* fdopen ne lasa sa citim raspunsul linie cu linie, cu fgets */
    FILE *in = fdopen(fd, "r");
    if (in == NULL) {
        perror("sched: fdopen");
        close(fd);
        return -1;
    }

    char buf[LINE_LEN];
    if (fgets(buf, sizeof(buf), in) == NULL) {
        fprintf(stderr, "sched: serverul nu a raspuns\n");
        fclose(in);
        return -1;
    }
    buf[strcspn(buf, "\r\n")] = '\0';

    /* Prima linie: "OK ..." sau "ERR <cod> <NUME>" */
    if (strncmp(buf, "OK", 2) == 0) {
        r->ok = 1;
        snprintf(r->head, sizeof(r->head), "%s", buf[2] == ' ' ? buf + 3 : buf + 2);
    } else if (sscanf(buf, "ERR %d %511s", &r->err_code, r->head) >= 1) {
        r->ok = 0;
    } else {
        fprintf(stderr, "sched: raspuns neasteptat de la server: \"%s\"\n", buf);
        fclose(in);
        return -1;
    }

    /* Restul liniilor (la LIST, HISTORY, HELP), pana se inchide conexiunea */
    while (r->count < MAX_LINES && fgets(buf, sizeof(buf), in) != NULL) {
        buf[strcspn(buf, "\r\n")] = '\0';
        snprintf(r->lines[r->count], LINE_LEN, "%s", buf);
        r->count++;
    }

    fclose(in);                           /* inchide si socketul */
    return 0;
}

const char *client_error_text(int code)
{
    switch (code) {
    case ERR_UNKNOWN_COMMAND: return "serverul nu cunoaste aceasta comanda";
    case ERR_INVALID_ARGS:    return "argumente lipsa sau gresite";
    case ERR_TASK_NOT_FOUND:  return "nu exista niciun task cu acest id";
    case ERR_INTERNAL:        return "eroare interna pe server (baza de date)";
    case ERR_UNKNOWN_TYPE:    return "tipul task-ului trebuie sa fie ONCE sau REPEAT";
    case ERR_INVALID_DATE:    return "data trebuie sa fie de forma \"YYYY-MM-DD HH:MM\"";
    case ERR_DATE_IN_PAST:    return "data aleasa este in trecut";
    case ERR_INVALID_CRON:    return "expresie cron invalida (5 campuri: minut ora zi luna zi_saptamana)";
    default:                  return "eroare necunoscuta";
    }
}
