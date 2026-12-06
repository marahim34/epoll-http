/*
 * poll() model: one thread watches every connection at once.
 *
 * All sockets are non-blocking. poll() sleeps until at least one of them is
 * ready (a new client to accept, data to read, room to write), then the loop
 * handles exactly those. A slow or idle client costs one array entry, not a
 * thread.
 *
 *   fds[0]     = the listener            conns[0] unused
 *   fds[1..n]  = one per client          conns[i] = its struct evconn
 *
 * Parts marked TODO(you) are yours to write. Read first: man 2 poll, man 2 accept4
 */
#include "evconn.h"
#include "models.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_FDS 4096

int run_poll(int listener)
{
    static struct pollfd fds[MAX_FDS];
    static struct evconn *conns[MAX_FDS];
    size_t n = 1;

    if (set_nonblocking(listener) != 0) {
        perror("set_nonblocking");
        return 1;
    }
    fds[0].fd = listener;
    fds[0].events = POLLIN;
    (void)conns;

    for (;;) {
        /*
         * TODO(you): the event loop.
         *  1. poll(fds, n, -1). On EINTR, continue.
         *  2. If fds[0] has POLLIN: accept clients in a loop until accept()
         *     fails with EAGAIN (several may be waiting). For each: make it
         *     non-blocking, malloc a struct evconn, evconn_init, and append it
         *     as fds[n] with events = POLLIN, conns[n] = the connection. If the
         *     array is full, close the new client.
         *  3. For every client i with revents != 0: next = evconn_step(conns[i]).
         *     NEXT_READ: events = POLLIN. NEXT_WRITE: events = POLLOUT.
         *     NEXT_CLOSE: close the fd, free the evconn, and remove entry i by
         *     moving the LAST entry into slot i (then look at slot i again).
         */
        if (poll(fds, n, -1) < 0 && errno != EINTR) {
            perror("poll");
            return 1;
        }
        int client = accept(listener, NULL, NULL);
        if (client >= 0)
            close(client);
    }
}
