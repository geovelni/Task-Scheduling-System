#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "task.h"

void executor_start(Task *t);

void executor_check(void);

#endif
