/* Messages between mpc_controller and cartpole_plant (QNX native IPC).
 *
 * The plant registers the name "cartpole" with name_attach(). The
 * controller opens it with name_open() and talks to it with MsgSend().
 * Message types start above _IO_MAX so that they cannot be confused with
 * the resource-manager messages that name_open() itself sends.
 */
#ifndef CARTPOLE_PROTO_H
#define CARTPOLE_PROTO_H

#include <stdint.h>

#define CARTPOLE_NAME "cartpole"

#ifdef __QNX__
#include <sys/iomsg.h>
#define CP_MSG_BASE (_IO_MAX + 0x100)
#else
#define CP_MSG_BASE 0x1100
#endif

enum {
    CP_APPLY = CP_MSG_BASE + 1, /* hold force u for dt seconds, reply with the new state */
    CP_KICK,                    /* push the system (disturbance), reply with the state */
    CP_RESET,                   /* back to the initial state, reply with the state */
};

typedef struct {
    uint16_t type;
    uint16_t pad;
    uint32_t seq;
    double a; /* CP_APPLY: force u [N];       CP_KICK: dv [m/s] */
    double b; /* CP_APPLY: duration dt [s];   CP_KICK: domega [rad/s] */
} cp_msg_t;

typedef struct {
    double x[4]; /* p, theta, v, omega */
    double t;    /* plant time [s] */
} cp_reply_t;

#endif
