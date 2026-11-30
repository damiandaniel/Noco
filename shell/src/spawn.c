#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "spawn.h"

/* Ask the kernel to discard exited children instead of leaving zombies.
 * This is done with SA_NOCLDWAIT rather than SIG_IGN on purpose: an ignored
 * SIGCHLD survives exec(), and would make every launched program think it
 * has no children to wait for. */
static void enable_auto_reap(void) {
    static int done = 0;
    if (done) return;
    done = 1;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_DFL;
    sa.sa_flags = SA_NOCLDWAIT;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCHLD, &sa, NULL);
}

int noco_spawn(const char *command) {
    if (!command || !*command) return 0;

    enable_auto_reap();

    pid_t pid = fork();
    if (pid < 0) {
        perror("noco: fork");
        return -1;
    }
    if (pid == 0) {
        setsid();
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }
    return 0;
}
