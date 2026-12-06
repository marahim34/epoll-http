/*
 * epoll-http: one HTTP server, several concurrency models.
 *
 *   epoll-http [-m blocking|thread|pool] [-w workers] [-q queue] [port]
 *
 * main() parses options, opens the listening socket and hands it to the
 * chosen model. Each model lives in its own model_*.c file and calls
 * serve_connection() for every client.
 */
#include "models.h"

#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s [-m blocking|thread|pool|poll|epoll|epoll-et] [-w workers] [-q queue] [port]\n", prog);
}

int main(int argc, char **argv)
{
    const char *model = "blocking";
    int workers = 8, queue_cap = 64, opt;
    while ((opt = getopt(argc, argv, "m:w:q:")) != -1) {
        switch (opt) {
        case 'm': model = optarg; break;
        case 'w': workers = atoi(optarg); break;
        case 'q': queue_cap = atoi(optarg); break;
        default: usage(argv[0]); return 2;
        }
    }
    int port = optind < argc ? atoi(argv[optind]) : 8080;
    if (port <= 0 || port > 65535 || workers < 1 || queue_cap < 1) {
        usage(argv[0]);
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
    printf("listening on port %d (%s model)\n", port, model);
    fflush(stdout);

    if (strcmp(model, "blocking") == 0)
        return run_blocking(listener);
    if (strcmp(model, "thread") == 0)
        return run_thread_per_connection(listener);
    if (strcmp(model, "pool") == 0)
        return run_pool(listener, workers, queue_cap);
    if (strcmp(model, "poll") == 0)
        return run_poll(listener);
    if (strcmp(model, "epoll") == 0)
        return run_epoll(listener, 0);
    if (strcmp(model, "epoll-et") == 0)
        return run_epoll(listener, 1);
    usage(argv[0]);
    return 2;
}
