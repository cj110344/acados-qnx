/* cpuload: burn CPU on N threads at a given priority, to show what the
 * scheduler does to the control loop.
 *
 * usage: cpuload [-n threads] [-p priority] [-t seconds]
 *   priority 0 = normal time-sharing (SCHED_OTHER), otherwise SCHED_FIFO.
 *   -t  run time; 0 = until killed. Default: until killed for SCHED_OTHER,
 *       20 s for SCHED_FIFO. FIFO threads on every CPU starve everything
 *       below them -- including the shell, sshd and the "kill" you would use
 *       to stop them -- so a FIFO load always ends by itself unless -t 0.
 *
 * With the controller at SCHED_FIFO 60 and cpuload below it (e.g. -p 30),
 * the control loop keeps every deadline. Put cpuload above it (-p 70) and
 * the controller starves: that is the scheduler working as specified, and
 * why the priority plan matters.
 */
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static double end_time;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static void *burn(void *arg)
{
    volatile double acc = 0.0;
    unsigned long i = 0;
    (void)arg;
    while (end_time <= 0 || now_s() < end_time) {
        acc += (double)(i++ % 7) * 1e-9;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    int opt, n = 1, prio = 0, i;
    double secs = -1.0; /* -1: default, see usage */
    pthread_t *th;

    while ((opt = getopt(argc, argv, "n:p:t:")) != -1) {
        switch (opt) {
        case 'n': n = atoi(optarg); break;
        case 'p': prio = atoi(optarg); break;
        case 't': secs = atof(optarg); break;
        default:
            fprintf(stderr, "usage: %s [-n threads] [-p priority] [-t seconds]\n", argv[0]);
            return 2;
        }
    }
    if (n < 1) n = 1;
    if (secs < 0) secs = prio > 0 ? 20.0 : 0.0;
    if (secs > 0) end_time = now_s() + secs;

    th = calloc((size_t)n, sizeof *th);
    for (i = 0; i < n; i++) {
        pthread_attr_t a;
        struct sched_param sp;
        memset(&sp, 0, sizeof sp);
        pthread_attr_init(&a);
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
        if (prio > 0) {
            pthread_attr_setschedpolicy(&a, SCHED_FIFO);
            sp.sched_priority = prio;
        } else {
            pthread_attr_setschedpolicy(&a, SCHED_OTHER);
#ifdef __QNX__
            sp.sched_priority = 10;
#endif
        }
        pthread_attr_setschedparam(&a, &sp);
        if (pthread_create(&th[i], &a, burn, NULL) != 0) {
            fprintf(stderr, "cannot create thread %d at priority %d\n", i, prio);
            return 1;
        }
    }
    if (secs > 0)
        printf("cpuload: %d thread(s) at %s %d for %.0f s\n", n, prio > 0 ? "SCHED_FIFO" : "SCHED_OTHER", prio, secs);
    else
        printf("cpuload: %d thread(s) at %s %d until killed\n", n, prio > 0 ? "SCHED_FIFO" : "SCHED_OTHER", prio);
    fflush(stdout);
    for (i = 0; i < n; i++) pthread_join(th[i], NULL);
    return 0;
}
