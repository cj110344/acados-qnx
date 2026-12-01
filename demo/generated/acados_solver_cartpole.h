/*
 * Copyright (c) The acados authors.
 *
 * This file is part of acados.
 *
 * Licensed under the 2-Clause BSD License.
 */

#ifndef ACADOS_SOLVER_cartpole_H_
#define ACADOS_SOLVER_cartpole_H_

#include "acados/utils/types.h"

#include "acados_c/ocp_nlp_interface.h"
#include "acados_c/external_function_interface.h"

#define CARTPOLE_NX     4
#define CARTPOLE_NZ     0
#define CARTPOLE_NU     1
#define CARTPOLE_NP     0
#define CARTPOLE_NP_GLOBAL     0
#define CARTPOLE_NBX    0
#define CARTPOLE_NBX0   4
#define CARTPOLE_NBU    1
#define CARTPOLE_NSBX   0
#define CARTPOLE_NSBU   0
#define CARTPOLE_NSH    0
#define CARTPOLE_NSH0   0
#define CARTPOLE_NSG    0
#define CARTPOLE_NSPHI  0
#define CARTPOLE_NSHN   0
#define CARTPOLE_NSGN   0
#define CARTPOLE_NSPHIN 0
#define CARTPOLE_NSPHI0 0
#define CARTPOLE_NSBXN  0
#define CARTPOLE_NS     0
#define CARTPOLE_NS0    0
#define CARTPOLE_NSN    0
#define CARTPOLE_NG     0
#define CARTPOLE_NBXN   0
#define CARTPOLE_NGN    0
#define CARTPOLE_NY0    5
#define CARTPOLE_NY     5
#define CARTPOLE_NYN    4
#define CARTPOLE_N      40
#define CARTPOLE_NH     0
#define CARTPOLE_NHN    0
#define CARTPOLE_NH0    0
#define CARTPOLE_NPHI0  0
#define CARTPOLE_NPHI   0
#define CARTPOLE_NPHIN  0
#define CARTPOLE_NR     0

#ifdef __cplusplus
extern "C" {
#endif


// ** capsule for solver data **
typedef struct cartpole_solver_capsule
{
    // acados objects
    ocp_nlp_in *nlp_in;
    ocp_nlp_out *nlp_out;
    ocp_nlp_out *sens_out;
    ocp_nlp_solver *nlp_solver;
    void *nlp_opts;
    ocp_nlp_plan_t *nlp_solver_plan;
    ocp_nlp_config *nlp_config;
    ocp_nlp_dims *nlp_dims;

    // number of expected runtime parameters
    unsigned int nlp_np;

    /* external functions */

    // dynamics

    external_function_external_param_casadi *expl_vde_forw;
    external_function_external_param_casadi *expl_vde_forw_p;
    external_function_external_param_casadi *expl_ode_fun;
    external_function_external_param_casadi *expl_vde_adj;




    // cost

    external_function_external_param_casadi *cost_y_fun;
    external_function_external_param_casadi *cost_y_fun_jac_ut_xt;







    external_function_external_param_casadi cost_y_0_fun;
    external_function_external_param_casadi cost_y_0_fun_jac_ut_xt;



    external_function_external_param_casadi cost_y_e_fun;
    external_function_external_param_casadi cost_y_e_fun_jac_ut_xt;


    // constraints







} cartpole_solver_capsule;

ACADOS_SYMBOL_EXPORT cartpole_solver_capsule * cartpole_acados_create_capsule(void);
ACADOS_SYMBOL_EXPORT int cartpole_acados_free_capsule(cartpole_solver_capsule *capsule);

ACADOS_SYMBOL_EXPORT int cartpole_acados_create(cartpole_solver_capsule * capsule);

ACADOS_SYMBOL_EXPORT int cartpole_acados_reset(cartpole_solver_capsule* capsule, int reset_qp_solver_mem, int reset_numerical_values, int reset_solver_options, int reset_x_to_x0_bar);

/**
 * Generic version of cartpole_acados_create which allows to use a different number of shooting intervals than
 * the number used for code generation. If new_time_steps=NULL and n_time_steps matches the number used for code
 * generation, the time-steps from code generation is used.
 */
ACADOS_SYMBOL_EXPORT int cartpole_acados_create_with_discretization(cartpole_solver_capsule * capsule, int n_time_steps, double* new_time_steps);
/**
 * Update the time step vector. Number N must be identical to the currently set number of shooting nodes in the
 * nlp_solver_plan. Returns 0 if no error occurred and a otherwise a value other than 0.
 */
ACADOS_SYMBOL_EXPORT int cartpole_acados_update_time_steps(cartpole_solver_capsule * capsule, int N, double* new_time_steps);
/**
 * This function is used for updating an already initialized solver with a different number of qp_cond_N.
 */
ACADOS_SYMBOL_EXPORT int cartpole_acados_update_qp_solver_cond_N(cartpole_solver_capsule * capsule, int qp_solver_cond_N);
ACADOS_SYMBOL_EXPORT int cartpole_acados_update_params(cartpole_solver_capsule * capsule, int stage, double *value, int np);
ACADOS_SYMBOL_EXPORT int cartpole_acados_update_params_sparse(cartpole_solver_capsule * capsule, int stage, int *idx, double *p, int n_update);
ACADOS_SYMBOL_EXPORT int cartpole_acados_set_p_global_and_precompute_dependencies(cartpole_solver_capsule* capsule, double* data, int data_len);

ACADOS_SYMBOL_EXPORT int cartpole_acados_solve(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT int cartpole_acados_setup_qp_matrices_and_factorize(cartpole_solver_capsule* capsule);



ACADOS_SYMBOL_EXPORT int cartpole_acados_free(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT void cartpole_acados_print_stats(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT int cartpole_acados_custom_update(cartpole_solver_capsule* capsule, double* data, int data_len);

ACADOS_SYMBOL_EXPORT ocp_nlp_in *cartpole_acados_get_nlp_in(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_out *cartpole_acados_get_nlp_out(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_out *cartpole_acados_get_sens_out(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_solver *cartpole_acados_get_nlp_solver(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_config *cartpole_acados_get_nlp_config(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT void *cartpole_acados_get_nlp_opts(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_dims *cartpole_acados_get_nlp_dims(cartpole_solver_capsule * capsule);
ACADOS_SYMBOL_EXPORT ocp_nlp_plan_t *cartpole_acados_get_nlp_plan(cartpole_solver_capsule * capsule);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif  // ACADOS_SOLVER_cartpole_H_
