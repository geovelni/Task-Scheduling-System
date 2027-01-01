#ifndef NET_H
#define NET_H

int server_start(int port);

void server_handle_client(int listen_fd);

#endif
