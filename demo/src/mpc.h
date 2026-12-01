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

/* Control period the OCP was generated for, in seconds. */
double mpc_period(void);

#endif
