/* Unit tests for the bounded thread-safe queue (src/queue.c). */
#include "../src/queue.h"

#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static void test_fifo_order(void)
{
    struct fd_queue q;
    CHECK(queue_init(&q, 4) == 0);
    for (int i = 10; i < 14; i++)
        CHECK(queue_try_push(&q, i) == 0);
    for (int i = 10; i < 14; i++) {
        int fd = -1;
        CHECK(queue_pop(&q, &fd) == 0);
        CHECK(fd == i);
    }
    queue_destroy(&q);
}

static void test_full_queue_rejects(void)
{
    struct fd_queue q;
    CHECK(queue_init(&q, 2) == 0);
    CHECK(queue_try_push(&q, 1) == 0);
    CHECK(queue_try_push(&q, 2) == 0);
    CHECK(queue_try_push(&q, 3) == -1);   /* full: must not wait, must not overwrite */
    int fd;
    CHECK(queue_pop(&q, &fd) == 0 && fd == 1);
    CHECK(queue_try_push(&q, 4) == 0);    /* room again */
    CHECK(queue_pop(&q, &fd) == 0 && fd == 2);
    CHECK(queue_pop(&q, &fd) == 0 && fd == 4);
    queue_destroy(&q);
}

static void test_wraparound(void)
{
    /* Push and pop many more items than the capacity, so head wraps around. */
    struct fd_queue q;
    CHECK(queue_init(&q, 3) == 0);
    for (int i = 0; i < 100; i++) {
        int fd = -1;
        CHECK(queue_try_push(&q, i) == 0);
        CHECK(queue_pop(&q, &fd) == 0);
        CHECK(fd == i);
    }
    queue_destroy(&q);
}

static void test_close_drains_then_stops(void)
{
    struct fd_queue q;
    CHECK(queue_init(&q, 4) == 0);
    CHECK(queue_try_push(&q, 7) == 0);
    queue_close(&q);
    CHECK(queue_try_push(&q, 8) == -1);   /* closed: no more pushes */
    int fd = -1;
    CHECK(queue_pop(&q, &fd) == 0 && fd == 7);   /* items already queued still come out */
    CHECK(queue_pop(&q, &fd) == -1);             /* then pop reports the end */
    queue_destroy(&q);
}

static void *pop_one(void *arg)
{
    int fd;
    return (void *)(long)queue_pop(arg, &fd);
}

static void test_close_wakes_waiting_threads(void)
{
    struct fd_queue q;
    CHECK(queue_init(&q, 4) == 0);
    pthread_t t[3];
    for (int i = 0; i < 3; i++)
        pthread_create(&t[i], NULL, pop_one, &q);
    usleep(100 * 1000);            /* let all three block in queue_pop */
    queue_close(&q);               /* must wake ALL of them, not just one */
    for (int i = 0; i < 3; i++) {
        void *ret;
        pthread_join(t[i], &ret);
        CHECK((long)ret == -1);
    }
    queue_destroy(&q);
}

/* Many producers and consumers at once: every item must come out exactly once. */
enum { PRODUCERS = 4, CONSUMERS = 4, PER_PRODUCER = 20000 };
static struct fd_queue shared;
static int seen[PRODUCERS * PER_PRODUCER];
static pthread_mutex_t seen_lock = PTHREAD_MUTEX_INITIALIZER;

static void *producer(void *arg)
{
    int base = (int)(long)arg * PER_PRODUCER;
    for (int i = 0; i < PER_PRODUCER; i++)
        while (queue_try_push(&shared, base + i) != 0)
            sched_yield();         /* full: try again (the server would answer 503) */
    return NULL;
}

static void *consumer(void *arg)
{
    (void)arg;
    int fd;
    while (queue_pop(&shared, &fd) == 0) {
        pthread_mutex_lock(&seen_lock);
        seen[fd]++;
        pthread_mutex_unlock(&seen_lock);
    }
    return NULL;
}

static void test_concurrent_exactly_once(void)
{
    CHECK(queue_init(&shared, 16) == 0);
    pthread_t p[PRODUCERS], c[CONSUMERS];
    for (long i = 0; i < CONSUMERS; i++)
        pthread_create(&c[i], NULL, consumer, NULL);
    for (long i = 0; i < PRODUCERS; i++)
        pthread_create(&p[i], NULL, producer, (void *)i);
    for (int i = 0; i < PRODUCERS; i++)
        pthread_join(p[i], NULL);
    queue_close(&shared);
    for (int i = 0; i < CONSUMERS; i++)
        pthread_join(c[i], NULL);

    int missing = 0, duplicated = 0;
    for (int i = 0; i < PRODUCERS * PER_PRODUCER; i++) {
        if (seen[i] == 0) missing++;
        if (seen[i] > 1) duplicated++;
    }
    if (missing || duplicated)
        fprintf(stderr, "concurrent test: %d items lost, %d items delivered twice\n", missing, duplicated);
    CHECK(missing == 0);
    CHECK(duplicated == 0);
    queue_destroy(&shared);
}

/* A deadlock or a lost wake-up would hang forever; turn it into a failure. */
static void on_alarm(int sig)
{
    (void)sig;
    static const char msg[] = "queue tests timed out after 20 s: deadlock, lost wake-up, "
                              "or a push that never succeeds\n";
    ssize_t ignored = write(STDERR_FILENO, msg, sizeof msg - 1); /* nothing to do if it fails */
    (void)ignored;
    _exit(1);
}

int main(void)
{
    signal(SIGALRM, on_alarm);
    alarm(20);
    test_fifo_order();
    test_full_queue_rejects();
    test_wraparound();
    test_close_drains_then_stops();
    test_close_wakes_waiting_threads();
    test_concurrent_exactly_once();
    if (failures) {
        fprintf(stderr, "%d queue check(s) failed\n", failures);
        return 1;
    }
    printf("all queue tests passed\n");
    return 0;
}
