#ifndef CLIENT_H
#define CLIENT_H

#define MAX_LINES 128
#define LINE_LEN  512

typedef struct {
    int  ok;
    int  err_code;
    char head[LINE_LEN];
    int  count;
    char lines[MAX_LINES][LINE_LEN];
} Response;

void client_set_server(const char *host, int port);

const char *client_server(void);

int client_send(const char *command, Response *r);

const char *client_error_text(int code);

#endif
