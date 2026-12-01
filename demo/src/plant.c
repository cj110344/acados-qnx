#include "plant.h"

#include <math.h>
#include <string.h>

#define M_CART 1.0
#define M_BALL 0.1
#define GRAV 9.81
#define LEN 0.8

static void f(const double x[PLANT_NX], double u, double dx[PLANT_NX])
{
    const double th = x[1], v = x[2], om = x[3];
    const double c = cos(th), s = sin(th);
    const double den = M_CART + M_BALL - M_BALL * c * c;
    dx[0] = v;
    dx[1] = om;
    dx[2] = (-M_BALL * LEN * s * om * om + M_BALL * GRAV * c * s + u) / den;
    dx[3] = (-M_BALL * LEN * c * s * om * om + u * c + (M_CART + M_BALL) * GRAV * s) / (LEN * den);
}

static void rk4(double x[PLANT_NX], double u, double h)
{
    double k1[PLANT_NX], k2[PLANT_NX], k3[PLANT_NX], k4[PLANT_NX], xt[PLANT_NX];
    int i;
    f(x, u, k1);
    for (i = 0; i < PLANT_NX; i++) xt[i] = x[i] + 0.5 * h * k1[i];
    f(xt, u, k2);
    for (i = 0; i < PLANT_NX; i++) xt[i] = x[i] + 0.5 * h * k2[i];
    f(xt, u, k3);
    for (i = 0; i < PLANT_NX; i++) xt[i] = x[i] + h * k3[i];
    f(xt, u, k4);
    for (i = 0; i < PLANT_NX; i++)
        x[i] += h / 6.0 * (k1[i] + 2.0 * k2[i] + 2.0 * k3[i] + k4[i]);
}

void plant_init(plant_t *pl, const double x0[PLANT_NX])
{
    memcpy(pl->x, x0, sizeof pl->x);
    pl->t = 0.0;
}

void plant_step(plant_t *pl, double u, double dt)
{
    int n = (int)ceil(dt / 1e-3);
    double h;
    int i;
    if (n < 1) n = 1;
    h = dt / n;
    for (i = 0; i < n; i++) rk4(pl->x, u, h);
    pl->t += dt;
}

void plant_kick(plant_t *pl, double dv, double domega)
{
    pl->x[2] += dv;
    pl->x[3] += domega;
}

double plant_wrapped_angle(const plant_t *pl)
{
    double a = fmod(pl->x[1] + M_PI, 2.0 * M_PI);
    if (a < 0) a += 2.0 * M_PI;
    return a - M_PI;
}
