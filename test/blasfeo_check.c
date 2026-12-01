/* blasfeo_check: check BLASFEO's optimized (assembly) kernels against its
 * own reference implementation, on the target.
 *
 * The QNX port changes how BLASFEO's hand-written x86_64 / ARMv8 assembly
 * is built, so this compares the high-performance routines that MPC relies
 * on (dgemm_nt, dpotrf_l, dtrsm_rltn, dgetrf_rp, dgemv_n) with
 * blasfeo_ref_* on random matrices of many sizes, including ones that are
 * not multiples of the kernel block sizes and non-zero offsets.
 *
 * Prints one line per routine; exit status 0 if every max relative error
 * is below 1e-10.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blasfeo.h"
#include "blasfeo_d_blasfeo_ref_api.h"

#define TOL 1e-10

static unsigned long long rng = 88172645463325252ULL;
static double rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (double)(rng >> 11) / 9007199254740992.0 * 2.0 - 1.0;
}

static void fill(struct blasfeo_dmat *A, int m, int n)
{
    int i, j;
    for (j = 0; j < n; j++)
        for (i = 0; i < m; i++) BLASFEO_DMATEL(A, i, j) = rnd();
}

static double maxrel(struct blasfeo_dmat *A, struct blasfeo_dmat *B, int m, int n)
{
    double e = 0.0, s = 1e-300;
    int i, j;
    for (j = 0; j < n; j++)
        for (i = 0; i < m; i++) {
            double a = BLASFEO_DMATEL(A, i, j), b = BLASFEO_DMATEL(B, i, j);
            if (fabs(a - b) > e) e = fabs(a - b);
            if (fabs(b) > s) s = fabs(b);
        }
    return e / s;
}

/* make A (n x n) symmetric positive definite: A = R R' + n I */
static void spd(struct blasfeo_dmat *A, struct blasfeo_dmat *R, int n)
{
    int i;
    fill(R, n, n);
    blasfeo_ref_dgemm_nt(n, n, n, 1.0, R, 0, 0, R, 0, 0, 0.0, A, 0, 0, A, 0, 0);
    for (i = 0; i < n; i++) BLASFEO_DMATEL(A, i, i) += n;
}

int main(void)
{
    static const int sizes[] = {1, 2, 3, 4, 5, 7, 8, 9, 12, 13, 16, 17, 23, 24, 31, 32, 33, 47, 48, 64, 75};
    const int ns = (int)(sizeof sizes / sizeof sizes[0]);
    const int NM = 80 + 4;
    struct blasfeo_dmat A, B, C, D1, D2, R;
    struct blasfeo_dvec x, y1, y2, z;
    double err_gemm = 0, err_potrf = 0, err_trsm = 0, err_getrf = 0, err_gemv = 0;
    int *ip1 = malloc(NM * sizeof(int)), *ip2 = malloc(NM * sizeof(int));
    int a, b, c, off, fails = 0;

    blasfeo_allocate_dmat(NM, NM, &A);
    blasfeo_allocate_dmat(NM, NM, &B);
    blasfeo_allocate_dmat(NM, NM, &C);
    blasfeo_allocate_dmat(NM, NM, &D1);
    blasfeo_allocate_dmat(NM, NM, &D2);
    blasfeo_allocate_dmat(NM, NM, &R);
    blasfeo_allocate_dvec(NM, &x);
    blasfeo_allocate_dvec(NM, &y1);
    blasfeo_allocate_dvec(NM, &y2);
    blasfeo_allocate_dvec(NM, &z);

    for (a = 0; a < ns; a++) {
        for (b = 0; b < ns; b += 3) {
            for (c = 0; c < ns; c += 4) {
                int m = sizes[a], n = sizes[b], k = sizes[c];
                for (off = 0; off <= 1; off++) {
                    double e;
                    fill(&A, NM, NM);
                    fill(&B, NM, NM);
                    fill(&C, NM, NM);
                    /* D = 0.7 * A B' - 1.3 * C */
                    blasfeo_dgemm_nt(m, n, k, 0.7, &A, off, 0, &B, 0, off, -1.3, &C, off, off, &D1, off, off);
                    blasfeo_ref_dgemm_nt(m, n, k, 0.7, &A, off, 0, &B, 0, off, -1.3, &C, off, off, &D2, off, off);
                    {
                        struct blasfeo_dmat *P = &D1, *Q = &D2;
                        double emax = 0.0, s = 1e-300;
                        int i, j;
                        for (j = 0; j < n; j++)
                            for (i = 0; i < m; i++) {
                                double u = BLASFEO_DMATEL(P, off + i, off + j), v = BLASFEO_DMATEL(Q, off + i, off + j);
                                if (fabs(u - v) > emax) emax = fabs(u - v);
                                if (fabs(v) > s) s = fabs(v);
                            }
                        e = emax / s;
                    }
                    if (e > err_gemm) err_gemm = e;
                }
            }
        }
    }

    for (a = 0; a < ns; a++) {
        int n = sizes[a], m;
        double e;
        /* Cholesky */
        spd(&A, &R, n);
        blasfeo_dpotrf_l(n, &A, 0, 0, &D1, 0, 0);
        blasfeo_ref_dpotrf_l(n, &A, 0, 0, &D2, 0, 0);
        {
            int i, j;
            /* compare lower triangle only */
            for (j = 0; j < n; j++)
                for (i = 0; i < j; i++) BLASFEO_DMATEL(&D1, i, j) = BLASFEO_DMATEL(&D2, i, j) = 0.0;
        }
        e = maxrel(&D1, &D2, n, n);
        if (e > err_potrf) err_potrf = e;

        /* triangular solve with the Cholesky factor: D = B * L^-T */
        for (b = 0; b < ns; b += 2) {
            m = sizes[b];
            fill(&B, m, n);
            blasfeo_dtrsm_rltn(m, n, 1.0, &D2, 0, 0, &B, 0, 0, &D1, 0, 0);
            blasfeo_ref_dtrsm_rltn(m, n, 1.0, &D2, 0, 0, &B, 0, 0, &C, 0, 0);
            e = maxrel(&D1, &C, m, n);
            if (e > err_trsm) err_trsm = e;
        }

        /* LU with row pivoting */
        fill(&A, n, n);
        blasfeo_dgetrf_rp(n, n, &A, 0, 0, &D1, 0, 0, ip1);
        blasfeo_ref_dgetrf_rp(n, n, &A, 0, 0, &D2, 0, 0, ip2);
        e = maxrel(&D1, &D2, n, n);
        if (memcmp(ip1, ip2, (size_t)n * sizeof(int)) != 0) e = 1.0;
        if (e > err_getrf) err_getrf = e;

        /* matrix-vector */
        for (b = 0; b < ns; b += 2) {
            int i;
            m = sizes[b];
            fill(&A, m, n);
            for (i = 0; i < n; i++) BLASFEO_DVECEL(&x, i) = rnd();
            for (i = 0; i < m; i++) BLASFEO_DVECEL(&y1, i) = rnd();
            blasfeo_dgemv_n(m, n, 1.1, &A, 0, 0, &x, 0, 0.4, &y1, 0, &z, 0);
            blasfeo_ref_dgemv_n(m, n, 1.1, &A, 0, 0, &x, 0, 0.4, &y1, 0, &y2, 0);
            {
                double emax = 0, s = 1e-300;
                for (i = 0; i < m; i++) {
                    double u = BLASFEO_DVECEL(&z, i), v = BLASFEO_DVECEL(&y2, i);
                    if (fabs(u - v) > emax) emax = fabs(u - v);
                    if (fabs(v) > s) s = fabs(v);
                }
                if (emax / s > err_gemv) err_gemv = emax / s;
            }
        }
    }

#define REPORT(name, e)                                                                        \
    do {                                                                                       \
        int ok = (e) < TOL;                                                                    \
        fails += !ok;                                                                          \
        printf("%-12s max rel. error %.2e  %s\n", name, (e), ok ? "OK" : "FAIL");              \
    } while (0)

    {
        char lib[256];
        blasfeo_processor_library_string(lib);
        printf("BLASFEO high-performance kernels vs reference implementation (library built for: %s)\n", lib);
    }
    REPORT("dgemm_nt", err_gemm);
    REPORT("dpotrf_l", err_potrf);
    REPORT("dtrsm_rltn", err_trsm);
    REPORT("dgetrf_rp", err_getrf);
    REPORT("dgemv_n", err_gemv);
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    return fails ? 1 : 0;
}
