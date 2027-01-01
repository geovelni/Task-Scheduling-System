#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "log.h"
#include "protocol.h"

#define EXTRA_TIME 5

static volatile int keep_running = 1;

static void stop_agent(int sig)
{
    (void)sig;
    keep_running = 0;
}

static int agent_start(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        log_msg(LOG_ERROR, "socket: %s", strerror(errno));
        return -1;
    }

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr = {0};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        log_msg(LOG_ERROR, "bind pe portul %d: %s", port, strerror(errno));
        close(fd);
        return -1;
    }

    if (listen(fd, 10) < 0) {
        log_msg(LOG_ERROR, "listen: %s", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

static int start_command(const char *command, const char *path)
{
    int pid = fork();
    if (pid != 0)
        return pid;

    setpgid(0, 0);

    int out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out >= 0) {
        dup2(out, 1);
        dup2(out, 2);
        close(out);
    }
    for (int i = 3; i < 1024; i++)
        close(i);

    execl("/bin/sh", "sh", "-c", command, (char *)NULL);
    perror("execl");
    _exit(127);
}

static int wait_command(int pid, int max_duration)
{
    long start = time(NULL);
    int status;

    while (waitpid(pid, &status, WNOHANG) == 0) {
        if (time(NULL) - start > max_duration + EXTRA_TIME) {
            log_msg(LOG_ALERT, "Comanda depaseste %d s, o opresc", max_duration);
            kill(-pid, SIGKILL);
            waitpid(pid, &status, 0);
            break;
        }
        usleep(100000);
    }

    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

static void send_output(int fd, const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return;

    char line[512];
    while (fgets(line, sizeof(line), f) != NULL)
        write(fd, line, strlen(line));
    fclose(f);
    unlink(path);
}

static void run_job(int fd, const char *from, int max_duration, const char *command)
{
    char path[64];
    snprintf(path, sizeof(path), "output/job_%d.out", getpid());

    log_msg(LOG_INFO, "Job de la %s: %s", from, command);

    long start = time(NULL);
    int pid = start_command(command, path);
    if (pid < 0) {
        log_msg(LOG_ERROR, "fork: %s", strerror(errno));
        dprintf(fd, "DONE 126\n");
        return;
    }

    int exit_code = wait_command(pid, max_duration);
    send_output(fd, path);
    dprintf(fd, "DONE %d\n", exit_code);

    if (exit_code == 0)
        log_msg(LOG_INFO, "Job terminat cu succes in %ld s", time(NULL) - start);
    else
        log_msg(LOG_ERROR, "Job terminat cu codul %d in %ld s", exit_code, time(NULL) - start);
}

static void handle_client(int fd, const char *from)
{
    signal(SIGCHLD, SIG_DFL);

    struct timeval timeout = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    char line[1024];
    int n = read(fd, line, sizeof(line) - 1);
    if (n <= 0) {
        log_msg(LOG_WARN, "%s s-a conectat fara sa trimita nimic", from);
        return;
    }
    line[n] = '\0';
    line[strcspn(line, "\r\n")] = '\0';

    int max_duration;
    char command[256];

    if (sscanf(line, "RUN %d %255[^\n]", &max_duration, command) == 2 && max_duration > 0) {
        run_job(fd, from, max_duration, command);
    } else if (strcmp(line, "PING") == 0) {
        dprintf(fd, "OK PONG\n");
    } else if (strncmp(line, "RUN", 3) == 0) {
        log_msg(LOG_WARN, "RUN cu argumente invalide de la %s: \"%s\"", from, line);
        dprintf(fd, "ERR %d ARGUMENTE_INVALIDE\n", ERR_INVALID_ARGS);
    } else {
        log_msg(LOG_WARN, "Mesaj necunoscut de la %s: \"%s\"", from, line);
        dprintf(fd, "ERR %d COMANDA_NECUNOSCUTA\n", ERR_UNKNOWN_COMMAND);
    }
}

int main(int argc, char *argv[])
{
    int port = AGENT_PORT;
    if (argc > 1)
        port = atoi(argv[1]);

    struct sigaction stop = {0};
    stop.sa_handler = stop_agent;
    sigaction(SIGINT, &stop, NULL);
    sigaction(SIGTERM, &stop, NULL);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);

    log_open("agent.log");
    mkdir("output", 0755);

    int listen_fd = agent_start(port);
    if (listen_fd < 0)
        return 1;

    printf(BOLD "=== AGENT pornit pe portul %d ===\n" RESET, port);
    log_msg(LOG_INFO, "Astept job-uri de la server");

    while (keep_running) {
        struct sockaddr_in client;
        socklen_t len = sizeof(client);

        int fd = accept(listen_fd, (struct sockaddr *)&client, &len);
        if (fd < 0) {
            if (errno != EINTR)
                log_msg(LOG_ERROR, "accept: %s", strerror(errno));
            continue;
        }

        char from[32];
        snprintf(from, sizeof(from), "%s", inet_ntoa(client.sin_addr));

        int pid = fork();
        if (pid == 0) {
            close(listen_fd);
            handle_client(fd, from);
            close(fd);
            _exit(0);
        }
        if (pid < 0)
            log_msg(LOG_ERROR, "fork: %s", strerror(errno));
        close(fd);
    }

    log_msg(LOG_INFO, "Agent oprit");
    close(listen_fd);
    log_close();
    return 0;
}
