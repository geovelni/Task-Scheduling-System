#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "task.h"

void scheduler_tick(void);

int scheduler_first_run(TaskType type, const char *schedule, long *next_run);

int  cron_is_valid(const char *expr);
long cron_next(const char *expr, long after);

void format_time(long t, char *buf, int size);

#endif
