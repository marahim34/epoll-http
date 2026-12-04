/*
 * Thread pool model: a fixed number of worker threads share the clients.
 *
 * The main thread only accepts connections and pushes them into a bounded
 * queue (queue.c). Workers pop sockets and serve them. When every worker is
 * busy and the queue is full, the client gets an immediate 503 instead of
 * waiting forever or making the server use unbounded memory.
 *
 *   accept() ──push──▶ [ fd | fd | fd ]  (capacity q) ──pop──▶ worker 1..w
 *              full? ──▶ 503
 *
 * Parts marked TODO(you) are yours to write.
 */
#include "conn.h"
#include "models.h"
#include "queue.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static void *worker(void *arg)
{
    struct fd_queue *q = arg;
    /*
     * TODO(you): loop forever: pop an fd from the queue and serve_connection()
     * it. When queue_pop returns -1 (queue closed), return NULL.
     */
    (void)q;
    return NULL;
}

int run_pool(int listener, int workers, int queue_capacity)
{
    struct fd_queue q;
    if (queue_init(&q, (size_t)queue_capacity) != 0) {
        perror("queue_init");
        return 1;
    }

    /*
     * TODO(you): start `workers` threads running worker(&q). Keep their
     * pthread_t values (an array from malloc). If creating one fails, report
     * it and return 1.
     */
    (void)worker; /* remove once your code uses it */
    (void)workers;

    for (;;) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            continue;
        }
        /*
         * TODO(you): hand the client to the workers with queue_try_push().
         * If the queue is full, answer with reject_busy(client) instead.
         */
        reject_busy(client);
    }
}
