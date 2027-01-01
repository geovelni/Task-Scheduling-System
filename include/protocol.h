#ifndef PROTOCOL_H
#define PROTOCOL_H

#define SERVER_PORT 9000
#define AGENT_PORT  9100

#define AGENT_UNREACHABLE 125

#define ERR_UNKNOWN_COMMAND  1
#define ERR_INVALID_ARGS     2
#define ERR_TASK_NOT_FOUND   3
#define ERR_INTERNAL         4
#define ERR_UNKNOWN_TYPE     5
#define ERR_INVALID_DATE     6
#define ERR_DATE_IN_PAST     7
#define ERR_INVALID_CRON     8
#define ERR_INVALID_AGENT    9

#endif
