/* cartpole_plant: the simulated cart-pole, as a QNX message-passing server.
 *
 * Registers "cartpole" with name_attach(). Each CP_APPLY message from the
 * controller advances the physics by dt with the given force and replies
 * with the new state: a synchronous send/receive/reply exchange, which is
 * how QNX processes normally talk to each other.
 *
 * A low-priority thread draws the cart-pole as ASCII art about 25 times a
 * second, so you can watch the controller work (-q turns it off).
 *
 * usage: cartpole_plant [-q] [-p priority]
 */
#ifndef __QNX__
#error "cartpole_plant uses QNX native IPC; on other systems use rt_mpc_sim"
#endif

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>

#include "ascii_view.h"
#include "plant.h"
#include "proto.h"

static plant_t plant;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static double last_u;
static unsigned long applies;

static const double X0[PLANT_NX] = {0.0, M_PI, 0.0, 0.0}; /* hanging down */

static void *view_thread(void *arg)
{
    char frame[ASCII_VIEW_BYTES];
    char status[256];
    struct timespec ts = {0, 40 * 1000 * 1000};
    (void)arg;
    for (;;) {
        double p, th, t, u;
        unsigned long n;
        pthread_mutex_lock(&lock);
        p = plant.x[0];
        th = plant_wrapped_angle(&plant);
        t = plant.t;
        u = last_u;
        n = applies;
        pthread_mutex_unlock(&lock);
        snprintf(status, sizeof status, "cartpole_plant  t=%7.2f s  x=%+6.2f m  angle=%+7.1f deg  F=%+6.1f N  msgs=%lu",
                 t, p, th * 180.0 / M_PI, u, n);
        ascii_view_render(frame, p, th, status);
        ascii_view_show(stdout, frame);
        nanosleep(&ts, NULL);
    }
    return NULL;
}

static void reply_state(int rcvid)
{
    cp_reply_t r;
    pthread_mutex_lock(&lock);
    memcpy(r.x, plant.x, sizeof r.x);
    r.t = plant.t;
    pthread_mutex_unlock(&lock);
    MsgReply(rcvid, EOK, &r, sizeof r);
}

int main(int argc, char **argv)
{
    name_attach_t *att;
    int opt, quiet = 0, prio = 0;
    union {
        struct _pulse pulse;
        uint16_t type;
        cp_msg_t cp;
    } msg;

    while ((opt = getopt(argc, argv, "qp:")) != -1) {
        switch (opt) {
        case 'q': quiet = 1; break;
        case 'p': prio = atoi(optarg); break;
        default:
            fprintf(stderr, "usage: %s [-q] [-p priority]\n", argv[0]);
            return 2;
        }
    }

    if (prio > 0) {
        struct sched_param sp = {.sched_priority = prio};
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
            fprintf(stderr, "warning: cannot set SCHED_FIFO %d\n", prio);
    }

    plant_init(&plant, X0);

    att = name_attach(NULL, CARTPOLE_NAME, 0);
    if (!att) {
        perror("name_attach(\"" CARTPOLE_NAME "\")");
        return 1;
    }

    if (!quiet) {
        pthread_attr_t a;
        struct sched_param sp = {.sched_priority = 5};
        pthread_t th;
        pthread_attr_init(&a);
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&a, SCHED_OTHER);
        pthread_attr_setschedparam(&a, &sp);
        pthread_create(&th, &a, view_thread, NULL);
    } else {
        printf("cartpole_plant: waiting for messages on \"%s\"\n", CARTPOLE_NAME);
    }

    for (;;) {
        int rcvid = MsgReceive(att->chid, &msg, sizeof msg, NULL);
        if (rcvid == -1) {
            perror("MsgReceive");
            break;
        }
        if (rcvid == 0) { /* pulse */
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
            continue;
        }
        /* name_open() sends a connect message first; accept it */
        if (msg.type == _IO_CONNECT) {
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg.type > _IO_BASE && msg.type <= _IO_MAX) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        switch (msg.cp.type) {
        case CP_APPLY:
            if (!(msg.cp.b > 0.0 && msg.cp.b < 1.0)) {
                MsgError(rcvid, EINVAL);
                break;
            }
            pthread_mutex_lock(&lock);
            plant_step(&plant, msg.cp.a, msg.cp.b);
            last_u = msg.cp.a;
            applies++;
            pthread_mutex_unlock(&lock);
            reply_state(rcvid);
            break;
        case CP_KICK:
            pthread_mutex_lock(&lock);
            plant_kick(&plant, msg.cp.a, msg.cp.b);
            pthread_mutex_unlock(&lock);
            reply_state(rcvid);
            break;
        case CP_RESET:
            pthread_mutex_lock(&lock);
            plant_init(&plant, X0);
            last_u = 0.0;
            applies = 0;
            pthread_mutex_unlock(&lock);
            reply_state(rcvid);
            break;
        default:
            MsgError(rcvid, ENOSYS);
            break;
        }
    }
    name_detach(att, 0);
    return 1;
}
