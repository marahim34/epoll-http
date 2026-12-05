/*
 * Serving one connection: read the request, answer it, close the socket.
 * Every concurrency model (blocking, threads, thread pool, ...) calls
 * serve_connection() for each accepted client.
 */
#include "conn.h"
#include "http.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

/* write() may send fewer bytes than asked; keep going until all are sent. */
static int write_all(int fd, const char *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, buf, len);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        buf += n;
        len -= (size_t)n;
    }
    return 0;
}

size_t format_response(char *out, size_t cap, const struct response *r)
{
    int n = snprintf(out, cap,
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: text/plain; charset=utf-8\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n"
                     "\r\n"
                     "%s",
                     r->status, r->reason, strlen(r->body), r->body);
    if (n < 0 || (size_t)n >= cap)
        return 0;
    return (size_t)n;
}

static void send_response(int fd, const struct response *r)
{
    char out[1024];
    size_t n = format_response(out, sizeof out, r);
    if (n > 0)
        write_all(fd, out, n);
}

/*
 * TCP is a byte stream, not a sequence of messages: one read() can return
 * half a request, or a request and a half. Keep reading until the blank line
 * that ends the headers arrives. Returns the number of bytes read, or -1.
 */
static ssize_t read_request(int fd, char *buf, size_t cap)
{
    size_t used = 0;
    while (used < cap) {
        ssize_t n = read(fd, buf + used, cap - used);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1; /* client closed before finishing its request */
        used += (size_t)n;
        if (http_find_header_end(buf, used))
            return (ssize_t)used;
    }
    return -1; /* headers too large */
}

struct response route_request(const char *buf, size_t len, int complete)
{
    struct http_request req;
    if (!complete || http_parse_request_line(buf, len, &req) != 0)
        return (struct response){400, "Bad Request", "bad request\n"};
    if (strcmp(req.method, "GET") != 0)
        return (struct response){405, "Method Not Allowed", "method not allowed\n"};
    if (strcmp(req.path, "/") != 0)
        return (struct response){404, "Not Found", "not found\n"};
    return (struct response){200, "OK", "hello from epoll-http\n"};
}

static void handle_client(int fd)
{
    char buf[REQUEST_BUF_SIZE];
    ssize_t len = read_request(fd, buf, sizeof buf);
    struct response r = route_request(buf, len < 0 ? 0 : (size_t)len, len >= 0);
    send_response(fd, &r);
}

/*
 * Close a client connection without losing the response we just sent.
 *
 * If we close() while the client's unread bytes are still in our receive
 * buffer (for example the rest of an oversized request), the kernel answers
 * with a TCP RST instead of a normal FIN, and the client's kernel discards the
 * response it already received. So: tell the client we are done sending,
 * drain what it is still sending for a short while, then close.
 */
static void close_lingering(int fd)
{
    char sink[4096];
    size_t drained = 0;
    struct timeval timeout = {.tv_sec = 1, .tv_usec = 0};

    shutdown(fd, SHUT_WR);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    while (drained < 64 * 1024) {
        ssize_t n = read(fd, sink, sizeof sink);
        if (n <= 0)
            break; /* EOF, timeout or error: stop draining */
        drained += (size_t)n;
    }
    close(fd);
}

void serve_connection(int fd)
{
    handle_client(fd);
    close_lingering(fd);
}

void reject_busy(int fd)
{
    static const struct response busy = {503, "Service Unavailable", "server busy, try again\n"};
    send_response(fd, &busy);
    close_lingering(fd);
}
