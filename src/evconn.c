/*
 * Event-loop connections: the state machine (written) and the non-blocking
 * I/O it relies on (yours to write, marked TODO(you)). See evconn.h.
 *
 * Read first:
 *   man 2 fcntl (F_GETFL, F_SETFL, O_NONBLOCK)    man 7 socket
 *   man 2 read and man 2 write: the EAGAIN / EWOULDBLOCK cases
 */
#include "evconn.h"
#include "http.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int set_nonblocking(int fd)
{
    /*
     * TODO(you): read the current flags with fcntl(fd, F_GETFL), add
     * O_NONBLOCK, and write them back with F_SETFL. Do not overwrite the
     * other flags. Return -1 if either call fails.
     */
    (void)fd;
    errno = ENOSYS;
    return -1;
}

int evconn_read(struct evconn *c)
{
    /*
     * TODO(you): loop while there is room in c->in:
     *   n = read(c->fd, c->in + c->in_len, sizeof c->in - c->in_len)
     *   - n > 0: c->in_len += n, keep going (there may be more)
     *   - n == 0: the client closed its side: return 1
     *   - n < 0 and errno is EAGAIN or EWOULDBLOCK: nothing more for now: return 0
     *   - n < 0 and errno is EINTR: try again
     *   - any other error: return -1
     * When the buffer is full, return 0 (the state machine answers 400).
     * Reading until EAGAIN matters for edge-triggered epoll: see the lesson.
     */
    (void)c;
    errno = ENOSYS;
    return -1;
}

int evconn_write(struct evconn *c)
{
    /*
     * TODO(you): loop while c->out_pos < c->out_len:
     *   n = write(c->fd, c->out + c->out_pos, c->out_len - c->out_pos)
     *   - n >= 0: c->out_pos += n
     *   - EAGAIN / EWOULDBLOCK: the socket buffer is full: return 0 (try later)
     *   - EINTR: try again
     *   - anything else: return -1
     * Return 1 once everything is sent.
     */
    (void)c;
    errno = ENOSYS;
    return -1;
}

void evconn_init(struct evconn *c, int fd)
{
    c->fd = fd;
    c->state = EV_READING;
    c->in_len = 0;
    c->out_len = 0;
    c->out_pos = 0;
}

/* Build the response for whatever has been received, and start sending it. */
static void prepare_response(struct evconn *c, int complete)
{
    struct response r = route_request(c->in, c->in_len, complete);
    c->out_len = format_response(c->out, sizeof c->out, &r);
    c->out_pos = 0;
    c->state = EV_WRITING;
}

enum evconn_next evconn_step(struct evconn *c)
{
    for (;;) {
        switch (c->state) {
        case EV_READING: {
            int r = evconn_read(c);
            if (r < 0)
                return NEXT_CLOSE;
            int complete = http_find_header_end(c->in, c->in_len) != NULL;
            if (complete || c->in_len == sizeof c->in) {
                prepare_response(c, complete);      /* full request, or too large: 400 */
                continue;
            }
            if (r == 1) {                           /* client left before finishing */
                if (c->in_len == 0)
                    return NEXT_CLOSE;              /* it never sent anything */
                prepare_response(c, 0);
                continue;
            }
            return NEXT_READ;
        }
        case EV_WRITING: {
            int w = evconn_write(c);
            if (w < 0)
                return NEXT_CLOSE;
            if (w == 0)
                return NEXT_WRITE;                  /* socket full: wait until writable */
            /* Everything is sent. Lingering close, without blocking: tell the
             * client we are done, then discard its input until it closes too,
             * so a TCP RST cannot destroy the response (see milestone 1). */
            shutdown(c->fd, SHUT_WR);
            c->state = EV_DRAINING;
            continue;
        }
        case EV_DRAINING: {
            int r = evconn_read(c);
            int was_full = c->in_len == sizeof c->in;
            c->in_len = 0;                          /* discard what was read */
            if (r != 0)
                return NEXT_CLOSE;                  /* client closed (or error): done */
            if (was_full)
                continue;                           /* more may be waiting: keep draining */
            return NEXT_READ;
        }
        }
    }
}
