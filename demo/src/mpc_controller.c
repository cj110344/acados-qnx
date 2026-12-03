/* mpc_controller: a hard-real-time MPC loop for the cart-pole.
 *
 * Every 20 ms (the OCP sampling time) a timer pulse releases the control
 * cycle. The cycle sends the last force to the plant, gets the new state
 * back, solves the MPC with acados (SQP-RTI) and keeps the result for the
 * next cycle. It records wake-up latency, solve time and response time
 * (release -> force ready); a cycle whose response exceeds the period is a
 * deadline miss.
 *
 * On QNX:
 *  - the cycle is released by a timer that delivers a pulse to the
 *    controller's own channel (timer_create + SIGEV_PULSE),
 *  - the plant is a separate process reached by name_open()/MsgSend(),
 *  - the controller thread runs SCHED_FIFO at -p priority (default 60),
 *  - /dev/mpc is a resource manager: `cat /dev/mpc` prints the live
 *    latency statistics, `echo kick > /dev/mpc` pushes the pole,
 *    `echo reset > /dev/mpc` restarts the swing-up, `echo clear > /dev/mpc`
 *    clears the statistics.
 *
 * Elsewhere (POSIX build, used for development on Linux) the plant runs
 * in-process and the cycle is released with clock_nanosleep(TIMER_ABSTIME).
 *
 * usage: mpc_controller [-p prio] [-t seconds] [-k kick_at_s[,kick_at_s...]] [-q] [-v]
 *   -t  run time, 0 = until killed (default 0 on QNX, 10 s elsewhere)
 *   -k  push the pole at these times (seconds since start)
 *   -q  no periodic status line
 *   -v  (POSIX build only) draw the cart-pole in the terminal
 */
#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "mpc.h"
#include "proto.h"
#include "rtstats.h"

#ifdef __QNX__
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#else
#include "ascii_view.h"
#include "plant.h"
#endif

#define MAX_KICKS 16
#define KICK_DV 0.0
#define KICK_DOMEGA 2.5 /* rad/s: a firm tap on the pole */

static rt_stats_t stats;
static pthread_mutex_t stats_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t stop;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static void on_signal(int sig)
{
    (void)sig;
    stop = 1;
}

/* ------------------------------------------------------------------ */
/* plant access                                                        */
/* ------------------------------------------------------------------ */

#ifdef __QNX__
static int plant_coid = -1;

static int plant_call(uint16_t type, double a, double b, double x[4])
{
    cp_msg_t m = {.type = type, .a = a, .b = b};
    cp_reply_t r;
    if (MsgSend(plant_coid, &m, sizeof m, &r, sizeof r) == -1) return -1;
    memcpy(x, r.x, sizeof r.x);
    return 0;
}
#else
static plant_t local_plant;
static const double X0[4] = {0.0, M_PI, 0.0, 0.0};
static int plant_call(uint16_t type, double a, double b, double x[4])
{
    switch (type) {
    case CP_APPLY: plant_step(&local_plant, a, b); break;
    case CP_KICK: plant_kick(&local_plant, a, b); break;
    case CP_RESET: plant_init(&local_plant, X0); break;
    default: return -1;
    }
    memcpy(x, local_plant.x, sizeof local_plant.x);
    return 0;
}
#endif

/* Commands from /dev/mpc are applied by the control thread at the start of
 * the next cycle, so that only that thread talks to the plant. */
/* A bit set, so that commands written back to back are all applied. */
#define CMD_KICK 1
#define CMD_RESET 2
#define CMD_CLEAR 4
static int pending_cmd;

/* ------------------------------------------------------------------ */
/* /dev/mpc resource manager (QNX)                                     */
/* ------------------------------------------------------------------ */

#ifdef __QNX__
static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t dev_attr;

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    char buf[2048];
    int len, status;
    off_t off;
    size_t n;

    if ((status = iofunc_read_verify(ctp, msg, ocb, NULL)) != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    pthread_mutex_lock(&stats_lock);
    len = rt_stats_format(&stats, buf, sizeof buf);
    pthread_mutex_unlock(&stats_lock);

    /* RESMGR_OCB_T is void unless redefined before <sys/resmgr.h>; the
     * default iofunc layer hands us an iofunc_ocb_t. */
    off = ((iofunc_ocb_t *)ocb)->offset;
    if (off >= len) {
        MsgReply(ctp->rcvid, 0, NULL, 0);
        return _RESMGR_NOREPLY;
    }
    n = (size_t)(len - off);
    if (n > msg->i.nbytes) n = msg->i.nbytes;
    ((iofunc_ocb_t *)ocb)->offset += n;
    MsgReply(ctp->rcvid, (long)n, buf + off, n);
    return _RESMGR_NOREPLY;
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    char cmd[64];
    size_t nbytes, n;
    int status;

    if ((status = iofunc_write_verify(ctp, msg, ocb, NULL)) != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    nbytes = _IO_WRITE_GET_NBYTES(msg);
    n = nbytes < sizeof cmd - 1 ? nbytes : sizeof cmd - 1;
    if (n > 0 && resmgr_msgget(ctp, cmd, n, sizeof msg->i) == -1) return errno;
    cmd[n] = '\0';

    if (strncmp(cmd, "kick", 4) == 0) __atomic_fetch_or(&pending_cmd, CMD_KICK, __ATOMIC_SEQ_CST);
    else if (strncmp(cmd, "reset", 5) == 0) __atomic_fetch_or(&pending_cmd, CMD_RESET, __ATOMIC_SEQ_CST);
    else if (strncmp(cmd, "clear", 5) == 0) __atomic_fetch_or(&pending_cmd, CMD_CLEAR, __ATOMIC_SEQ_CST);
    else return EINVAL;

    _IO_SET_WRITE_NBYTES(ctp, nbytes);
    return EOK;
}

static void *resmgr_thread(void *arg)
{
    dispatch_t *dpp = arg;
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) {
        perror("dispatch_context_alloc");
        return NULL;
    }
    while (!stop) {
        if (dispatch_block(ctp) == NULL) continue;
        dispatch_handler(ctp);
    }
    return NULL;
}

static int start_resmgr(const char *path)
{
    dispatch_t *dpp;
    pthread_t th;
    pthread_attr_t a;
    struct sched_param sp = {.sched_priority = 10};

    if (!(dpp = dispatch_create())) {
        perror("dispatch_create");
        return -1;
    }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.write = io_write;
    iofunc_attr_init(&dev_attr, S_IFNAM | 0666, NULL, NULL);
    if (resmgr_attach(dpp, NULL, path, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &dev_attr) == -1) {
        perror("resmgr_attach");
        return -1;
    }
    pthread_attr_init(&a);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_RR);
    pthread_attr_setschedparam(&a, &sp);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &a, resmgr_thread, dpp) != 0) {
        fprintf(stderr, "cannot start resource manager thread\n");
        return -1;
    }
    return 0;
}
#endif

/* ------------------------------------------------------------------ */
/* status printer                                                      */
/* ------------------------------------------------------------------ */

static void *status_thread(void *arg)
{
    char line[256];
    struct timespec ts = {1, 0};
    (void)arg;
    while (!stop) {
        nanosleep(&ts, NULL);
        pthread_mutex_lock(&stats_lock);
        rt_stats_line(&stats, line, sizeof line);
        pthread_mutex_unlock(&stats_lock);
        fprintf(stderr, "%s\n", line);
    }
    return NULL;
}

static void start_low_prio_thread(void *(*fn)(void *))
{
    pthread_t th;
    pthread_attr_t a;
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    pthread_attr_init(&a);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_OTHER);
#ifdef __QNX__
    sp.sched_priority = 10;
#endif
    pthread_attr_setschedparam(&a, &sp);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &a, fn, NULL) != 0) {
        pthread_attr_setinheritsched(&a, PTHREAD_INHERIT_SCHED);
        pthread_create(&th, &a, fn, NULL);
    }
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    int opt, prio = 60, quiet = 0, view = 0, nkicks = 0, next_kick = 0;
    double run_s = -1.0, kicks[MAX_KICKS];
    double period, x[4], u = 0.0, t0;
    long k;
    mpc_t *mpc;
    char report[2048];

    while ((opt = getopt(argc, argv, "p:t:k:qv")) != -1) {
        switch (opt) {
        case 'p': prio = atoi(optarg); break;
        case 't': run_s = atof(optarg); break;
        case 'k': {
            char *s = optarg, *e;
            while (*s && nkicks < MAX_KICKS) {
                kicks[nkicks++] = strtod(s, &e);
                if (e == s) break;
                s = (*e == ',') ? e + 1 : e;
            }
            break;
        }
        case 'q': quiet = 1; break;
        case 'v': view = 1; break;
        default:
            fprintf(stderr, "usage: %s [-p prio] [-t seconds] [-k t1,t2,...] [-q] [-v]\n", argv[0]);
            return 2;
        }
    }
#ifdef __QNX__
    if (run_s < 0) run_s = 0.0;
    (void)view;
#else
    if (run_s < 0) run_s = 10.0;
#endif

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    mpc = mpc_create();
    if (!mpc) {
        fprintf(stderr, "acados solver creation failed\n");
        return 1;
    }
    period = mpc_period();
    rt_stats_init(&stats, period * 1e6);

#ifdef __QNX__
    plant_coid = name_open(CARTPOLE_NAME, 0);
    if (plant_coid == -1) {
        perror("name_open(\"" CARTPOLE_NAME "\") - is cartpole_plant running?");
        return 1;
    }
    if (start_resmgr("/dev/mpc") != 0) fprintf(stderr, "warning: /dev/mpc not available\n");
#else
    plant_init(&local_plant, X0);
#endif
    if (plant_call(CP_RESET, 0, 0, x) != 0) {
        perror("plant reset");
        return 1;
    }

    if (!quiet) start_low_prio_thread(status_thread);

    /* switch this (the control) thread to SCHED_FIFO */
    {
        struct sched_param sp = {.sched_priority = prio};
        int e = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
        if (e != 0) fprintf(stderr, "warning: SCHED_FIFO %d not set (%s); timing will not be real-time\n", prio, strerror(e));
    }

#ifdef __QNX__
    /* periodic timer -> pulse on a private channel */
    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    int self_coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    timer_t tid;
    struct itimerspec its;
    struct _pulse pulse;
    const int PULSE_TICK = _PULSE_CODE_MINAVAIL;
    long period_ns = (long)llround(period * 1e9);

    if (chid == -1 || self_coid == -1) {
        perror("channel");
        return 1;
    }
    SIGEV_PULSE_INIT(&ev, self_coid, prio, PULSE_TICK, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &tid) == -1) {
        perror("timer_create");
        return 1;
    }
    {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        ts.tv_sec += 1; /* first release one second from now, on a whole second */
        ts.tv_nsec = 0;
        t0 = (double)ts.tv_sec;
        its.it_value = ts;
        its.it_interval.tv_sec = period_ns / 1000000000L;
        its.it_interval.tv_nsec = period_ns % 1000000000L;
        if (timer_settime(tid, TIMER_ABSTIME, &its, NULL) == -1) {
            perror("timer_settime");
            return 1;
        }
    }
#else
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    next.tv_sec += 1;
    next.tv_nsec = 0;
    t0 = (double)next.tv_sec;
#endif

    /* k is the index of the next period to serve; release(k) = t0 + k * period */
    for (k = 0; !stop; k++) {
        double release, woke, done, solve_us;
        long nskip = 0, i;
        int st;

#ifdef __QNX__
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) {
            if (errno == EINTR) continue;
            perror("MsgReceivePulse");
            break;
        }
        if (pulse.code != PULSE_TICK) {
            k--;
            continue;
        }
#else
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        next.tv_nsec += (long)llround(period * 1e9);
        while (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
#endif
        woke = now_s();
        {
            /* Index of the period whose release time has passed most
             * recently (1 us tolerance for rounding; a pulse never arrives
             * before its release). If the controller was starved, pulses
             * for several periods are queued and would otherwise be served
             * back to back with stale release times; instead skip to the
             * current period (the skipped ones are counted as misses below,
             * after operator commands such as "clear" are applied), drop
             * the queued pulses of periods already handled, and let the
             * plant run on with the last force over the skipped time. */
            long cur = (long)floor((woke - t0 + 1e-6) / period);
            if (cur < k) {
                k--; /* stale pulse */
                continue;
            }
            nskip = cur - k;
            k = cur;
            release = t0 + (double)k * period;
        }
        /* the plant kept running with the last force during skipped periods */
        for (i = 0; i < nskip; i++) {
            if (plant_call(CP_APPLY, u, period, x) != 0) break;
        }

        /* operator commands and scheduled kicks */
        {
            int c = __atomic_exchange_n(&pending_cmd, 0, __ATOMIC_SEQ_CST);
            if (c & CMD_RESET) {
                plant_call(CP_RESET, 0, 0, x);
                mpc_reset(mpc, x); /* the old trajectory is meaningless now */
                u = 0.0;
            }
            if (c & CMD_KICK) plant_call(CP_KICK, KICK_DV, KICK_DOMEGA, x);
            if (c & CMD_CLEAR) {
                pthread_mutex_lock(&stats_lock);
                rt_stats_init(&stats, period * 1e6);
                pthread_mutex_unlock(&stats_lock);
            }
        }
        if (next_kick < nkicks && release - t0 >= kicks[next_kick]) {
            plant_call(CP_KICK, KICK_DV, KICK_DOMEGA, x);
            next_kick++;
        }

        if (nskip > 0) {
            pthread_mutex_lock(&stats_lock);
            rt_stats_skipped(&stats, (uint64_t)nskip);
            pthread_mutex_unlock(&stats_lock);
        }

        /* apply last force for one period, read the new state */
        if (plant_call(CP_APPLY, u, period, x) != 0) {
            perror("plant");
            break;
        }
        st = mpc_step(mpc, x, &u, &solve_us);
        done = now_s();
        /* A failed QP leaves a useless warm start behind (typically after
         * the loop was starved and the state ran far from the predicted
         * trajectory): start the next iteration from the measured state. */
        if (st != 0 && st != 2) mpc_reset(mpc, x);

        pthread_mutex_lock(&stats_lock);
        /* the timer may fire a fraction of a microsecond before the nominal
         * release because of clock-period rounding; report that as 0 */
        rt_stats_cycle(&stats, woke > release ? (woke - release) * 1e6 : 0.0, solve_us, (done - release) * 1e6, st);
        pthread_mutex_unlock(&stats_lock);

#ifndef __QNX__
        if (view && (k % 2 == 0)) {
            char frame[ASCII_VIEW_BYTES], status[256];
            double a = fmod(x[1] + M_PI, 2 * M_PI);
            if (a < 0) a += 2 * M_PI;
            a -= M_PI;
            snprintf(status, sizeof status, "t=%6.2f s  x=%+6.2f m  angle=%+7.1f deg  F=%+6.1f N  solve=%6.1f us",
                     release - t0, x[0], a * 180.0 / M_PI, u, solve_us);
            ascii_view_render(frame, x[0], a, status);
            ascii_view_show(stdout, frame);
        }
#endif
        if (run_s > 0 && release - t0 >= run_s) break;
    }

    stop = 1;
    pthread_mutex_lock(&stats_lock);
    rt_stats_format(&stats, report, sizeof report);
    pthread_mutex_unlock(&stats_lock);
    printf("\n%s", report);
    {
        double a = fmod(x[1] + M_PI, 2 * M_PI);
        if (a < 0) a += 2 * M_PI;
        printf("final state: x=%+.3f m  angle=%+.2f deg  (0 deg = upright)\n", x[0], (a - M_PI) * 180.0 / M_PI);
    }
    mpc_free(mpc);
    /* exit status: 1 solver errors, 3 only deadline misses, 0 clean run
     * (run-on-target.sh can tolerate 3 with ALLOW_MISSES=1) */
    if (stats.solver_errors) return 1;
    return stats.misses ? 3 : 0;
}
