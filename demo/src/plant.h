/* Cart-pole plant model, integrated independently of the controller.
 *
 * State x = [p, theta, v, omega]: cart position [m], pole angle [rad]
 * (0 = upright, pi = hanging), cart velocity [m/s], pole rate [rad/s].
 * Input u = horizontal force on the cart [N].
 *
 * Same physical parameters as the MPC model in demo/gen/generate.py, but
 * a separate fixed-step RK4 implementation, so the controller does not
 * simulate itself.
 */
#ifndef CARTPOLE_PLANT_H
#define CARTPOLE_PLANT_H

#define PLANT_NX 4

typedef struct {
    double x[PLANT_NX];
    double t;          /* simulated time [s] */
} plant_t;

void plant_init(plant_t *pl, const double x0[PLANT_NX]);

/* Advance the plant by dt seconds with the force u held constant
 * (zero-order hold), using RK4 substeps of at most 1 ms. */
void plant_step(plant_t *pl, double u, double dt);

/* Add an instantaneous push: a change of cart velocity [m/s] and pole rate
 * [rad/s], as if someone hit the system. */
void plant_kick(plant_t *pl, double dv, double domega);

/* Pole angle wrapped to (-pi, pi]. */
double plant_wrapped_angle(const plant_t *pl);

#endif
