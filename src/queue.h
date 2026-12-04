#ifndef EPOLL_HTTP_QUEUE_H
#define EPOLL_HTTP_QUEUE_H

#include <pthread.h>
#include <stddef.h>

/*
 * A bounded, thread-safe FIFO queue of file descriptors.
 *
 * The thread pool's acceptor pushes each new client socket; worker threads
 * pop them. The queue has a fixed capacity so that a flood of clients turns
 * into fast 503 answers (back-pressure) instead of unbounded memory use.
 */
struct fd_queue {
    int *items;            /* ring buffer of `capacity` slots */
    size_t capacity;
    size_t head;           /* index of the oldest item */
    size_t count;          /* number of items currently stored */
    int closed;            /* set by queue_close(): no more pushes, wake everyone */
    pthread_mutex_t lock;  /* protects every field above */
    pthread_cond_t not_empty;   /* signalled when an item is added or the queue closes */
};

/* Set up an empty queue with room for `capacity` items. 0 on success, -1 on error. */
int queue_init(struct fd_queue *q, size_t capacity);

/* Add fd at the tail WITHOUT waiting. Returns 0, or -1 if the queue is full
 * or closed (the caller then rejects the client). */
int queue_try_push(struct fd_queue *q, int fd);

/* Remove the oldest fd into *fd, waiting while the queue is empty.
 * Returns 0, or -1 once the queue is closed and empty (time to stop). */
int queue_pop(struct fd_queue *q, int *fd);

/* Mark the queue closed and wake every waiting thread. */
void queue_close(struct fd_queue *q);

/* Free the queue's memory. Only call when no thread uses it any more. */
void queue_destroy(struct fd_queue *q);

#endif
