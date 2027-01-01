#ifndef TASK_H
#define TASK_H

typedef enum {
    TASK_ONCE,
    TASK_REPEAT
} TaskType;

typedef struct {
    int      id;
    char     name[64];
    TaskType type;
    char     schedule[64];
    char     command[256];
    long     next_run;
    int      active;
    int      max_duration;
    char     agent[64];
} Task;

typedef struct {
    int  id;
    int  task_id;
    long start;
    int  duration;
    int  exit_code;
    char result[16];
} Run;

#endif
