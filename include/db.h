#ifndef DB_H
#define DB_H

#include "task.h"

int  db_open(const char *path);
void db_close(void);

int db_add_task(Task *t);
int db_update_task(Task *t);
int db_delete_task(int id);
int db_get_task(int id, Task *t);

int db_get_tasks(Task *list, int max);
int db_get_due_tasks(long now, Task *list, int max);

int db_save_run(Run *r);
int db_get_runs(int task_id, Run *list, int max);
int db_average_duration(int task_id, double *average);

#endif
