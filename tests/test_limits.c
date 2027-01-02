// The wall-clock limits of an exploration do not count the time its process was suspended: a child runs the limit
// thread with a 3 s stall limit, is stopped for 9 s, and must still be alive just after it resumes.
#include "core_internal.h"
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void rest(double s) {
    struct timespec t = { (time_t)s, (long)((s - (time_t)s) * 1e9) };
    nanosleep(&t, NULL);
}

int main(void) {
    const pid_t child = fork();
    if (child < 0) return 1;
    if (!child) {
        static Shared sh; static DpCoreResult out; static DpCoreConfig cfg;
        cfg.stall_secs = 3; sh.cfg = &cfg; sh.out = &out;
        pthread_mutex_init(&sh.mu, NULL); pthread_cond_init(&sh.cv, NULL);
        limits_main(&sh);
        _exit(sh.halt);
    }
    int st = 0;
    rest(1.0); kill(child, SIGSTOP); rest(9.0); kill(child, SIGCONT); rest(0.8);
    if (waitpid(child, &st, WNOHANG)) { puts("FAILED: the suspended time was counted as stagnation"); return 1; }
    for (int i = 0; i < 60 && !waitpid(child, &st, WNOHANG); i++) rest(0.1);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 2) { kill(child, SIGKILL); puts("FAILED: the stall limit no longer fires"); return 1; }
    puts("limits: suspended time not counted");
    return 0;
}
