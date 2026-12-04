/*
 * Blocking model (milestone 1): one client at a time.
 *
 * accept() waits for a client, then serve_connection() reads and answers it.
 * While one client is being served nobody else is, so a single slow or idle
 * client stops the whole server. The threaded models fix that.
 */
#include "conn.h"
#include "models.h"

#include <errno.h>
#include <stdio.h>
#include <sys/socket.h>

int run_blocking(int listener)
{
    for (;;) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            continue;
        }
        serve_connection(client);
    }
}
