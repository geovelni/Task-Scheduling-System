#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#include "notify.h"
#include "log.h"

#define ALERT_SCRIPT "scripts/alert.sh"

static void write_alert_log(const char *when, int task_id, const char *task_name, const char *reason)
{
    FILE *f = fopen("alerts.log", "a");
    if (f == NULL) {
        log_msg(LOG_ERROR, "Nu pot deschide alerts.log");
        return;
    }
    fprintf(f, "[%s] ALERTA task %d (%s): %s\n", when, task_id, task_name, reason);
    fclose(f);
}

static void run_alert_script(int task_id, const char *task_name, const char *reason)
{
    if (access(ALERT_SCRIPT, X_OK) != 0)
        return;

    char id_text[16];
    snprintf(id_text, sizeof(id_text), "%d", task_id);

    int pid = fork();
    if (pid < 0) {
        log_msg(LOG_ERROR, "Nu pot porni scriptul de alerta");
        return;
    }

    if (pid == 0) {
        if (fork() == 0) {
            for (int i = 3; i < 1024; i++)
                close(i);
            execl(ALERT_SCRIPT, ALERT_SCRIPT, id_text, task_name, reason, (char *)NULL);
            _exit(127);
        }
        _exit(0);
    }

    waitpid(pid, NULL, 0);
}

void notify(int task_id, const char *task_name, const char *reason)
{
    char when[32];
    time_t now = time(NULL);
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", localtime(&now));

    write_alert_log(when, task_id, task_name, reason);
    run_alert_script(task_id, task_name, reason);
}
