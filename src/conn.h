#ifndef EPOLL_HTTP_CONN_H
#define EPOLL_HTTP_CONN_H

/* Read one request from the connected socket fd, answer it, and close fd. */
void serve_connection(int fd);

/* Answer 503 Service Unavailable without reading the request, and close fd.
 * Used when the server is too busy to accept more work. */
void reject_busy(int fd);

#endif
