/*
 * Thread-per-connection model: every accepted client gets its own thread.
 *
 * A slow client now only blocks its own thread, so other clients are served
 * in parallel. The cost: one thread (and its stack, 8 MiB of address space by
 * default) per connection, and creating a thread for every request.
 *
 * Parts marked TODO(you) are yours to write. Read first:
 *   man 3 pthread_create    man 3 pthread_detach    TLPI chapter 29
 */
#include "conn.h"
#include "models.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

/* The function each new thread runs. `arg` carries the client socket. */
static void *connection_thread(void *arg)
{
    /*
     * TODO(you): get the client fd out of `arg`, free whatever memory was
     * used to pass it, then serve_connection(fd). Return NULL.
     */
    (void)arg;
    return NULL;
}

int run_thread_per_connection(int listener)
{
    (void)connection_thread; /* remove once your code uses it */
    for (;;) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            continue;
        }
        /*
         * TODO(you): start a thread running connection_thread for this client.
         *   - Pass the fd to the thread. Do NOT pass &client: that variable is
         *     overwritten by the next accept() while the thread may not have
         *     read it yet. Allocate a small int with malloc, or see the lesson
         *     for another way.
         *   - Nobody will pthread_join these threads, so detach each one
         *     (pthread_detach, or create it detached), otherwise every
         *     finished thread leaks its resources, like a zombie process.
         *   - If pthread_create fails: report it, close the client, continue.
         */
        close(client);
    }
}
