CC     = gcc
CFLAGS = -Wall -Wextra -Iinclude
LIBS   = -lsqlite3

SERVER_SRC = src/server/main.c src/server/net.c src/server/log.c \
             src/scheduler/scheduler.c src/scheduler/cron_parse.c \
             src/executor/executor.c \
             src/db/db.c src/notify/notify.c

CLIENT_SRC = src/client/sched.c src/client/client_net.c

AGENT_SRC  = src/agent/agent.c src/server/log.c

all: schedulerd sched agentd

schedulerd: $(SERVER_SRC) include/*.h
	$(CC) $(CFLAGS) -o schedulerd $(SERVER_SRC) $(LIBS)

sched: $(CLIENT_SRC) include/*.h
	$(CC) $(CFLAGS) -o sched $(CLIENT_SRC)

agentd: $(AGENT_SRC) include/*.h
	$(CC) $(CFLAGS) -o agentd $(AGENT_SRC)

clean:
	rm -f schedulerd sched agentd

.PHONY: all clean
