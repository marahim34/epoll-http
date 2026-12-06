#ifndef EPOLL_HTTP_EVCONN_H
#define EPOLL_HTTP_EVCONN_H

#include "conn.h"

#include <stddef.h>

/*
 * One client connection in an event-loop server (poll or epoll models).
 *
 * The socket is non-blocking, so nothing ever waits: every read or write
 * does what it can right now and the connection remembers where it is.
 *
 *   READING ──request complete──▶ WRITING ──all sent──▶ DRAINING ──client closed──▶ (close)
 *      │                             │                     shutdown(SHUT_WR), discard input
 *      └─ client left without a request, or an error ─────────────────────────────▶ (close)
 */
enum evconn_state { EV_READING, EV_WRITING, EV_DRAINING };

struct evconn {
    int fd;
    enum evconn_state state;
    char in[REQUEST_BUF_SIZE];   /* request bytes received so far */
    size_t in_len;
    char out[1024];              /* the complete response */
    size_t out_len;              /* its length */
    size_t out_pos;              /* how much of it has been sent */
};

/* What the event loop should wait for next on this connection. */
enum evconn_next { NEXT_READ, NEXT_WRITE, NEXT_CLOSE };

/* Prepare a connection for the accepted (already non-blocking) socket fd. */
void evconn_init(struct evconn *c, int fd);

/* Advance the connection as far as possible without waiting, and say what to
 * wait for next. Call it whenever the socket is readable or writable. On
 * NEXT_CLOSE the caller must close c->fd and forget the connection. */
enum evconn_next evconn_step(struct evconn *c);

/* --- Yours to write (TODO(you) in evconn.c) ------------------------------ */

/* Put fd into non-blocking mode. 0 on success, -1 on error. */
int set_nonblocking(int fd);

/* Read everything available right now into c->in after c->in_len, without
 * waiting, until the socket has no more data (EAGAIN) or c->in is full.
 * Returns 0 if it stopped because there is nothing more for now (or the
 * buffer is full), 1 if the client closed its side (read returned 0), and
 * -1 on any other error. */
int evconn_read(struct evconn *c);

/* Send c->out from c->out_pos towards c->out_len, without waiting, until it
 * is all sent or the socket cannot take more (EAGAIN). Returns 1 when all of
 * it has been sent, 0 if some remains for later, -1 on error. */
int evconn_write(struct evconn *c);

#endif
