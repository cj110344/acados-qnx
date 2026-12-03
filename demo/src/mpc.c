#include "mpc.h"

#include <stdlib.h>

#include "acados/utils/types.h"
#include "acados_c/ocp_nlp_interface.h"
#include "acados_solver_cartpole.h"

struct mpc {
    cartpole_solver_capsule *cap;
    ocp_nlp_config *config;
    ocp_nlp_dims *dims;
    ocp_nlp_in *in;
    ocp_nlp_out *out;
    ocp_nlp_solver *solver;
};

/* Must match T_HORIZON / N_HORIZON in demo/gen/generate.py (0.8 s / 40). */
#define MPC_TF 0.8
double mpc_period(void) { return MPC_TF / (double)CARTPOLE_N; }

mpc_t *mpc_create(void)
{
    mpc_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->cap = cartpole_acados_create_capsule();
    if (!m->cap || cartpole_acados_create(m->cap) != 0) {
        free(m);
        return NULL;
    }
    m->config = cartpole_acados_get_nlp_config(m->cap);
    m->dims = cartpole_acados_get_nlp_dims(m->cap);
    m->in = cartpole_acados_get_nlp_in(m->cap);
    m->out = cartpole_acados_get_nlp_out(m->cap);
    m->solver = cartpole_acados_get_nlp_solver(m->cap);
    return m;
}

void mpc_free(mpc_t *m)
{
    if (!m) return;
    cartpole_acados_free(m->cap);
    cartpole_acados_free_capsule(m->cap);
    free(m);
}

void mpc_reset(mpc_t *m, const double x[MPC_NX])
{
    double u0[1] = {0.0};
    int i;
    /* zero primal/dual iterates, reset integrator and QP memory */
    cartpole_acados_reset(m->cap, 1, 0, 0, 0);
    for (i = 0; i <= CARTPOLE_N; i++) {
        ocp_nlp_out_set(m->config, m->dims, m->out, m->in, i, "x", (void *)x);
        if (i < CARTPOLE_N) ocp_nlp_out_set(m->config, m->dims, m->out, m->in, i, "u", u0);
    }
}

int mpc_step(mpc_t *m, const double x[MPC_NX], double *u, double *solve_us)
{
    double t = 0.0;
    int status;
    /* initial state constraint: lbx = ubx = x */
    ocp_nlp_constraints_model_set(m->config, m->dims, m->in, m->out, 0, "lbx", (void *)x);
    ocp_nlp_constraints_model_set(m->config, m->dims, m->in, m->out, 0, "ubx", (void *)x);
    status = cartpole_acados_solve(m->cap);
    ocp_nlp_out_get(m->config, m->dims, m->out, 0, "u", u);
    ocp_nlp_get(m->solver, "time_tot", &t);
    *solve_us = t * 1e6;
    return status;
}
