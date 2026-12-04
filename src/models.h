#ifndef EPOLL_HTTP_MODELS_H
#define EPOLL_HTTP_MODELS_H

/*
 * Concurrency models. Each takes the listening socket, serves clients
 * forever with serve_connection() (see conn.h), and returns only on a fatal
 * error (exit status for main).
 */
int run_blocking(int listener);                                  /* model_blocking.c */
int run_thread_per_connection(int listener);                     /* model_thread.c   */
int run_pool(int listener, int workers, int queue_capacity);     /* model_pool.c     */

#endif
