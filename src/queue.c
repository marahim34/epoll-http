/*
 * Bounded thread-safe FIFO of file descriptors. See queue.h for the contract.
 *
 * Parts marked TODO(you) are yours to write. Read first:
 *   man 3 pthread_mutex_lock    man 3 pthread_cond_wait    man 3 pthread_cond_broadcast
 *   OSTEP chapters 28-30 (locks, condition variables), TLPI chapter 30
 */
#include "queue.h"

#include <errno.h>
#include <stdlib.h>

int queue_init(struct fd_queue *q, size_t capacity)
{
    q->items = malloc(capacity * sizeof *q->items);
    if (q->items == NULL)
        return -1;
    q->capacity = capacity;
    q->head = 0;
    q->count = 0;
    q->closed = 0;
    if (pthread_mutex_init(&q->lock, NULL) != 0) {
        free(q->items);
        return -1;
    }
    if (pthread_cond_init(&q->not_empty, NULL) != 0) {
        pthread_mutex_destroy(&q->lock);
        free(q->items);
        return -1;
    }
    return 0;
}

int queue_try_push(struct fd_queue *q, int fd)
{
    /*
     * TODO(you): under q->lock:
     *   - if the queue is closed or full (count == capacity), unlock and return -1
     *   - otherwise store fd at the tail: slot (head + count) % capacity, count++
     *   - wake ONE waiting worker (pthread_cond_signal on not_empty)
     * Every path that locked the mutex must unlock it before returning.
     */
    (void)q;
    (void)fd;
    errno = ENOSYS;
    return -1;
}

int queue_pop(struct fd_queue *q, int *fd)
{
    /*
     * TODO(you): under q->lock:
     *   - WHILE the queue is empty and not closed: pthread_cond_wait(&q->not_empty, &q->lock)
     *     (a loop, not an if: wake-ups can be spurious, and another worker may
     *     have taken the item before this one got the lock back)
     *   - if it is still empty (so it was closed): unlock, return -1
     *   - otherwise take the item at head, advance head modulo capacity, count--
     *   - unlock, store it in *fd, return 0
     */
    (void)q;
    (void)fd;
    errno = ENOSYS;
    return -1;
}

void queue_close(struct fd_queue *q)
{
    /*
     * TODO(you): under q->lock, set closed = 1, then wake ALL waiting workers
     * (pthread_cond_broadcast): every one of them must notice and stop.
     */
    (void)q;
}

void queue_destroy(struct fd_queue *q)
{
    pthread_cond_destroy(&q->not_empty);
    pthread_mutex_destroy(&q->lock);
    free(q->items);
    q->items = NULL;
}
