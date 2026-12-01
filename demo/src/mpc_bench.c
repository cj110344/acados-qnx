/* mpc_bench: closed-loop swing-up as fast as possible (no timer), to
 * measure the MPC solve time alone, e.g. to compare BLASFEO targets
 * (GENERIC vs the hand-written assembly kernels) on the same machine.
 *
 * usage: mpc_bench [-n cycles] [-r repeats]
 * Prints min / median / p99 / max solve time and whether the pole ended up
 * upright (a functional check that the solver gives correct results).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mpc.h"
#include "plant.h"

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
    int opt, n = 250, reps = 4, r, k, bad = 0, errors = 0;
    double *t;
    const double x0[4] = {0.0, M_PI, 0.0, 0.0};

    while ((opt = getopt(argc, argv, "n:r:")) != -1) {
        if (opt == 'n') n = atoi(optarg);
        else if (opt == 'r') reps = atoi(optarg);
        else {
            fprintf(stderr, "usage: %s [-n cycles] [-r repeats]\n", argv[0]);
            return 2;
        }
    }
    t = calloc((size_t)n * (size_t)reps, sizeof *t);

    for (r = 0; r < reps; r++) {
        mpc_t *m = mpc_create();
        plant_t pl;
        double u = 0.0, ang;
        if (!m) {
            fprintf(stderr, "solver creation failed\n");
            return 1;
        }
        plant_init(&pl, x0);
        for (k = 0; k < n; k++) {
            int st = mpc_step(m, pl.x, &u, &t[r * n + k]);
            if (st != 0 && st != 2) errors++;
            plant_step(&pl, u, mpc_period());
        }
        ang = plant_wrapped_angle(&pl);
        if (fabs(ang) > 0.05 || fabs(pl.x[0]) > 0.5) bad++;
        printf("run %d: final angle %+.4f rad, cart %+.3f m\n", r, ang, pl.x[0]);
        mpc_free(m);
    }
    qsort(t, (size_t)n * (size_t)reps, sizeof *t, cmp);
    {
        size_t N = (size_t)n * (size_t)reps;
        printf("solve time over %zu solves [us]: min %.1f  median %.1f  p99 %.1f  max %.1f\n", N, t[0], t[N / 2],
               t[(size_t)(0.99 * (double)(N - 1))], t[N - 1]);
    }
    printf("solver errors: %d   runs not upright at the end: %d of %d\n", errors, bad, reps);
    free(t);
    return (bad || errors) ? 1 : 0;
}
