/*
 * epoll model: like poll, but the kernel keeps the interest list.
 *
 * With poll, every call passes the whole array and the kernel scans all of
 * it: O(n) per call even if one socket is ready. With epoll you register each
 * socket once (epoll_ctl) and epoll_wait returns only the ready ones.
 *
 * Two modes:
 *   level-triggered (default): "this socket IS readable"; reported again
 *     on every epoll_wait while data remains.
 *   edge-triggered (EPOLLET, -m epoll-et): "this socket BECAME readable";
 *     reported once per change, so you must read until EAGAIN, or the
 *     remaining data is never reported again. evconn_read() already reads
 *     until EAGAIN, which is what makes edge-triggered mode safe here.
 *
 * Parts marked TODO(you) are yours to write.
 * Read first: man 7 epoll (all of it), man 2 epoll_ctl, man 2 epoll_wait
 */
#include "evconn.h"
#include "models.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_EVENTS 256

int run_epoll(int listener, int edge_triggered)
{
    if (set_nonblocking(listener) != 0) {
        perror("set_nonblocking");
        return 1;
    }
    int ep = epoll_create1(EPOLL_CLOEXEC);
    if (ep < 0) {
        perror("epoll_create1");
        return 1;
    }
    unsigned trigger = edge_triggered ? EPOLLET : 0;
    (void)trigger;

    /*
     * TODO(you): register the listener: epoll_ctl(ep, EPOLL_CTL_ADD, listener, &ev)
     * with ev.events = EPOLLIN and ev.data.ptr = NULL (NULL marks "the listener").
     */

    struct epoll_event events[MAX_EVENTS];
    for (;;) {
        int ready = epoll_wait(ep, events, MAX_EVENTS, -1);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            perror("epoll_wait");
            return 1;
        }
        /*
         * TODO(you): for each of the `ready` events:
         *  - data.ptr == NULL (the listener): accept until EAGAIN; for each new
         *    client: set_nonblocking, malloc + evconn_init, then EPOLL_CTL_ADD
         *    with events = EPOLLIN | trigger and data.ptr = the evconn.
         *  - otherwise: c = data.ptr; next = evconn_step(c);
         *      NEXT_READ:  EPOLL_CTL_MOD to EPOLLIN | trigger
         *      NEXT_WRITE: EPOLL_CTL_MOD to EPOLLOUT | trigger
         *      NEXT_CLOSE: close(c->fd) (this also removes it from epoll), free(c)
         *    Only change the registration when the wanted direction changes.
         */
        (void)events;
    }
}
