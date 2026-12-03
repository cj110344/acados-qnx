/* Thin wrapper around the acados-generated cart-pole MPC (SQP-RTI). */
#ifndef CARTPOLE_MPC_H
#define CARTPOLE_MPC_H

#define MPC_NX 4

typedef struct mpc mpc_t;

mpc_t *mpc_create(void);
void mpc_free(mpc_t *m);

/* Solve for the current state x; writes the first control into *u and the
 * solver wall time in microseconds into *solve_us. Returns the acados
 * status (0 success, 2 max iterations; others are errors). */
int mpc_step(mpc_t *m, const double x[MPC_NX], double *u, double *solve_us);

/* Forget the previous solution (the warm start of SQP-RTI) and the QP
 * solver memory, and initialize every shooting node at state x with zero
 * input. Call it when the plant state jumps (a reset, or after the loop was
 * starved and the old trajectory no longer describes the system). */
void mpc_reset(mpc_t *m, const double x[MPC_NX]);

/* Control period the OCP was generated for, in seconds. */
double mpc_period(void);

#endif
