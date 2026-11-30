#ifndef NOCO_SPAWN_H
#define NOCO_SPAWN_H

/* Runs a command line through /bin/sh in its own session, without waiting
 * for it. Finished children are reaped automatically, and the child starts
 * with default signal handling so programs that wait on their own
 * subprocesses behave normally. Returns 0 on success, -1 if fork failed. */
int noco_spawn(const char *command);

#endif
