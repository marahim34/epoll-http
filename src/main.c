/*
 * Milestone 1: a blocking HTTP server that serves one client at a time.
 *
 * Deliberately simple: accept() blocks until a client connects, then read()
 * blocks until that client sends its request. While one client is being
 * served, nobody else is. Milestone 2 replaces this with an epoll event loop.
 */
#include "conn.h"

#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static int open_listener(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;

    /* Without this, restarting the server fails with EADDRINUSE for about a
     * minute while the previous socket sits in TIME_WAIT. */
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons((unsigned short)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(fd, SOMAXCONN) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : 8080;
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "usage: %s [port]\n", argv[0]);
        return 2;
    }

    /* A client that disconnects mid-response would otherwise raise SIGPIPE
     * on our next write() and kill the whole server. */
    signal(SIGPIPE, SIG_IGN);

    int listener = open_listener(port);
    if (listener < 0) {
        perror("listen");
        return 1;
    }
    printf("listening on port %d\n", port);
    fflush(stdout);

    for (;;) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            continue;
        }
        serve_connection(client);
    }
}
