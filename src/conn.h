#ifndef EPOLL_HTTP_CONN_H
#define EPOLL_HTTP_CONN_H

#include <stddef.h>

/* Requests whose headers do not fit in this many bytes are rejected with 400. */
#define REQUEST_BUF_SIZE 8192

struct response {
    int status;
    const char *reason;
    const char *body;
};

/* Decide the answer to a request. buf holds len bytes of it; complete is 0
 * if the headers never finished (client closed early, or too large). */
struct response route_request(const char *buf, size_t len, int complete);

/* Write the full HTTP response (status line, headers, body) into out.
 * Returns its length, or 0 if it does not fit in cap bytes. */
size_t format_response(char *out, size_t cap, const struct response *r);

/* Blocking helpers used by the blocking and threaded models: */

/* Read one request from the connected socket fd, answer it, and close fd. */
void serve_connection(int fd);

/* Answer 503 Service Unavailable without reading the request, and close fd.
 * Used when the server is too busy to accept more work. */
void reject_busy(int fd);

#endif
