/*
 * Unit tests for the event-loop connection (src/evconn.c).
 *
 * Each test uses a socketpair(): one end plays the server's client socket
 * (handed to evconn), the other end plays the remote client.
 */
#include "../src/evconn.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int failures;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,      \
                    __LINE__, #cond);                                   \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* sv[0] = the server side (non-blocking), sv[1] = the "remote client".
 * Uses fcntl directly so that the other tests do not depend on (or hang
 * because of) set_nonblocking, which has its own test. */
static int make_pair(int sv[2])
{
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0)
        return -1;
    return fcntl(sv[0], F_SETFL, fcntl(sv[0], F_GETFL) | O_NONBLOCK);
}

/* read() from the remote end, but give up after one second instead of
 * hanging forever when the code under test never sent anything. */
static ssize_t read_wait(int fd, char *buf, size_t len)
{
    struct pollfd p = { .fd = fd, .events = POLLIN };
    if (poll(&p, 1, 1000) != 1)
        return -1;
    return read(fd, buf, len);
}

static void test_set_nonblocking_keeps_other_flags(void)
{
    int sv[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    CHECK(fcntl(sv[0], F_SETFL, O_APPEND) == 0);
    CHECK(set_nonblocking(sv[0]) == 0);
    int flags = fcntl(sv[0], F_GETFL);
    CHECK(flags & O_NONBLOCK);
    CHECK(flags & O_APPEND);
    CHECK(set_nonblocking(-1) == -1);
    close(sv[0]);
    close(sv[1]);
}

static void test_read_returns_0_when_nothing_is_waiting(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    struct evconn c;
    evconn_init(&c, sv[0]);
    CHECK(evconn_read(&c) == 0);        /* must not block */
    CHECK(c.in_len == 0);
    CHECK(write(sv[1], "GET ", 4) == 4);
    CHECK(write(sv[1], "/ HTTP", 6) == 6);
    CHECK(evconn_read(&c) == 0);        /* reads both writes, then EAGAIN */
    CHECK(c.in_len == 10);
    CHECK(memcmp(c.in, "GET / HTTP", 10) == 0);
    close(sv[0]);
    close(sv[1]);
}

static void test_read_returns_1_at_eof(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    struct evconn c;
    evconn_init(&c, sv[0]);
    CHECK(write(sv[1], "abc", 3) == 3);
    close(sv[1]);
    CHECK(evconn_read(&c) == 1);
    CHECK(c.in_len == 3);
    close(sv[0]);
}

static void test_read_stops_when_buffer_is_full(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    int big = 64 * 1024;
    CHECK(setsockopt(sv[1], SOL_SOCKET, SO_SNDBUF, &big, sizeof big) == 0);
    struct evconn c;
    evconn_init(&c, sv[0]);
    char chunk[REQUEST_BUF_SIZE + 100];
    memset(chunk, 'a', sizeof chunk);
    CHECK(write(sv[1], chunk, sizeof chunk) == (ssize_t)sizeof chunk);
    CHECK(evconn_read(&c) == 0);
    CHECK(c.in_len == sizeof c.in);     /* filled exactly, no overflow */
    close(sv[0]);
    close(sv[1]);
}

static void test_write_resumes_after_eagain(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    /* Fill the socket so that nothing more fits. */
    char junk[4096];
    memset(junk, 'x', sizeof junk);
    size_t stuffed = 0;
    for (;;) {
        ssize_t n = write(sv[0], junk, sizeof junk);
        if (n < 0)
            break;
        stuffed += (size_t)n;
    }
    CHECK(errno == EAGAIN || errno == EWOULDBLOCK);

    struct evconn c;
    evconn_init(&c, sv[0]);
    memcpy(c.out, "HELLO", 5);
    c.out_len = 5;
    CHECK(evconn_write(&c) == 0);       /* full: must not block */

    /* The client reads everything; now there is room. */
    char buf[4096];
    while (stuffed > 0) {
        ssize_t n = read_wait(sv[1], buf, sizeof buf);
        if (n <= 0)
            break;
        stuffed -= (size_t)n;
    }
    int r;
    for (int tries = 0; (r = evconn_write(&c)) == 0 && tries < 1000; tries++)
        ;
    CHECK(r == 1);
    CHECK(c.out_pos == 5);
    char got[5];
    size_t have = 0;
    while (have < sizeof got) {
        ssize_t n = read_wait(sv[1], got + have, sizeof got - have);
        if (n <= 0)
            break;
        have += (size_t)n;
    }
    CHECK(have == 5 && memcmp(got, "HELLO", 5) == 0);
    close(sv[0]);
    close(sv[1]);
}

static void test_write_reports_errors(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    close(sv[1]);                       /* nobody to send to: EPIPE */
    struct evconn c;
    evconn_init(&c, sv[0]);
    memcpy(c.out, "x", 1);
    c.out_len = 1;
    CHECK(evconn_write(&c) == -1);
    close(sv[0]);
}

static void test_full_request_through_the_state_machine(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    struct evconn c;
    evconn_init(&c, sv[0]);

    CHECK(evconn_step(&c) == NEXT_READ);        /* nothing yet */
    const char *part1 = "GET / HTTP/1.1\r\nHo";
    const char *part2 = "st: x\r\n\r\n";
    CHECK(write(sv[1], part1, strlen(part1)) == (ssize_t)strlen(part1));
    CHECK(evconn_step(&c) == NEXT_READ);        /* incomplete */
    CHECK(write(sv[1], part2, strlen(part2)) == (ssize_t)strlen(part2));
    CHECK(evconn_step(&c) == NEXT_READ);        /* answered, now draining */
    CHECK(c.state == EV_DRAINING);

    char resp[1024];
    ssize_t n = read_wait(sv[1], resp, sizeof resp - 1);
    CHECK(n > 0);
    resp[n > 0 ? n : 0] = '\0';
    CHECK(strncmp(resp, "HTTP/1.1 200", 12) == 0);
    CHECK(strstr(resp, "hello from epoll-http") != NULL);

    close(sv[1]);                               /* client closes */
    CHECK(evconn_step(&c) == NEXT_CLOSE);
    close(sv[0]);
}

static void test_client_that_leaves_silently_is_closed(void)
{
    int sv[2];
    CHECK(make_pair(sv) == 0);
    struct evconn c;
    evconn_init(&c, sv[0]);
    close(sv[1]);
    CHECK(evconn_step(&c) == NEXT_CLOSE);
    close(sv[0]);
}

static void on_alarm(int sig)
{
    (void)sig;
    const char msg[] = "test_evconn: timed out (did something block?)\n";
    ssize_t ignored = write(2, msg, sizeof msg - 1);
    (void)ignored;
    _exit(1);
}

int main(void)
{
    signal(SIGALRM, on_alarm);
    signal(SIGPIPE, SIG_IGN);
    alarm(20);

    test_set_nonblocking_keeps_other_flags();
    test_read_returns_0_when_nothing_is_waiting();
    test_read_returns_1_at_eof();
    test_read_stops_when_buffer_is_full();
    test_write_resumes_after_eagain();
    test_write_reports_errors();
    test_full_request_through_the_state_machine();
    test_client_that_leaves_silently_is_closed();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("all evconn tests passed\n");
    return 0;
}
