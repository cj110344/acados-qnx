"""Generate the C code of the cart-pole MPC used by the real-time demo.

Runs on the development host (Linux x86_64, with acados_template installed).
The output, demo/generated/, is plain C99 that depends only on acados,
HPIPM and BLASFEO, so it cross-compiles for QNX 8.0 without Python on
the target.

Model: the acados "pendulum on a cart" example (M=1 kg cart, m=0.1 kg
ball, l=0.8 m rod). Task: swing the pendulum up from hanging (theta=pi)
to upright (theta=0) and keep it there, with |F| <= 80 N.

Real-time settings: horizon 0.8 s with 40 shooting intervals (20 ms each),
SQP_RTI (one QP per control period), HPIPM as the QP solver.
"""

import os
import shutil
import sys

import numpy as np
import scipy.linalg
from acados_template import AcadosModel, AcadosOcp, AcadosOcpSolver
from casadi import SX, cos, sin, vertcat

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "generated")

N_HORIZON = 40
T_HORIZON = 0.8          # seconds -> 20 ms per interval = control period
F_MAX = 80.0


def cartpole_model() -> AcadosModel:
    M, m, g, l = 1.0, 0.1, 9.81, 0.8
    p, theta, v, omega = (SX.sym(n) for n in ("p", "theta", "v", "omega"))
    F = SX.sym("F")
    x = vertcat(p, theta, v, omega)
    xdot = SX.sym("xdot", 4)
    c, s = cos(theta), sin(theta)
    den = M + m - m * c * c
    f_expl = vertcat(
        v,
        omega,
        (-m * l * s * omega * omega + m * g * c * s + F) / den,
        (-m * l * c * s * omega * omega + F * c + (M + m) * g * s) / (l * den),
    )
    model = AcadosModel()
    model.name = "cartpole"
    model.x, model.u, model.xdot = x, vertcat(F), xdot
    model.f_expl_expr = f_expl
    model.f_impl_expr = xdot - f_expl
    return model


def build_ocp() -> AcadosOcp:
    ocp = AcadosOcp()
    ocp.model = cartpole_model()
    Q = 2 * np.diag([1e3, 1e3, 1e-2, 1e-2])
    R = 2 * np.diag([1e-2])
    ocp.cost.cost_type = "NONLINEAR_LS"
    ocp.cost.cost_type_e = "NONLINEAR_LS"
    ocp.cost.W = scipy.linalg.block_diag(Q, R)
    ocp.cost.W_e = Q
    ocp.model.cost_y_expr = vertcat(ocp.model.x, ocp.model.u)
    ocp.model.cost_y_expr_e = ocp.model.x
    ocp.cost.yref = np.zeros(5)
    ocp.cost.yref_e = np.zeros(4)
    ocp.constraints.lbu = np.array([-F_MAX])
    ocp.constraints.ubu = np.array([F_MAX])
    ocp.constraints.idxbu = np.array([0])
    ocp.constraints.x0 = np.array([0.0, np.pi, 0.0, 0.0])

    so = ocp.solver_options
    so.N_horizon = N_HORIZON
    so.tf = T_HORIZON
    so.integrator_type = "ERK"
    so.sim_method_num_stages = 4
    so.sim_method_num_steps = 1
    so.nlp_solver_type = "SQP_RTI"
    so.qp_solver = "PARTIAL_CONDENSING_HPIPM"
    so.hessian_approx = "GAUSS_NEWTON"
    so.qp_solver_iter_max = 50
    ocp.name = "cartpole"
    ocp.code_export_directory = OUT
    return ocp


def main() -> int:
    ocp = build_ocp()
    # Generate C code only; building and the Python wrapper are not needed.
    ocp.json_file = "cartpole_ocp.json"
    AcadosOcpSolver.generate(ocp, verbose=False)
    # Keep only what the QNX build needs: the OCP solver and the CasADi
    # functions. The rest (host Makefile, Cython stub, JSON with absolute
    # host paths, example mains, sim solver) is not used on the target.
    keep = {"acados_solver_cartpole.c", "acados_solver_cartpole.h", "cartpole_model", "cartpole_cost"}
    for name in os.listdir(OUT):
        if name not in keep:
            path = os.path.join(OUT, name)
            if os.path.isdir(path):
                shutil.rmtree(path)
            else:
                os.remove(path)
    print(f"generated C code in {os.path.normpath(OUT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
