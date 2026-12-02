/* Latency statistics for a periodic control loop.
 *
 * All times are in microseconds. A cycle "misses its deadline" when the
 * control output is ready later than one period after the scheduled
 * release time of that cycle.
 */
#ifndef RTSTATS_H
#define RTSTATS_H

#include <stdint.h>
#include <stdio.h>

#define RT_HIST_BINS 128      /* log2-ish buckets, see rtstats.c */

typedef struct {
    uint64_t n;
    double min, max, sum, sumsq;
    uint64_t hist[RT_HIST_BINS];
} rt_series_t;

typedef struct {
    rt_series_t wakeup;       /* release time -> controller running */
    rt_series_t solve;        /* MPC solve time */
    rt_series_t response;     /* release time -> control output ready */
    uint64_t cycles;
    uint64_t misses;          /* response > period, plus skipped periods */
    uint64_t skipped;         /* periods never served (controller starved) */
    uint64_t solver_errors;   /* acados status not 0 (SUCCESS) or 2 (MAXITER) */
    double period_us;
} rt_stats_t;

void rt_stats_init(rt_stats_t *s, double period_us);
void rt_series_add(rt_series_t *r, double us);
double rt_series_mean(const rt_series_t *r);
/* Approximate percentile (0..100) from the histogram, upper bin edge. */
double rt_series_percentile(const rt_series_t *r, double pct);

/* One cycle: wakeup latency, solve time and response time, all in us. */
void rt_stats_cycle(rt_stats_t *s, double wakeup_us, double solve_us, double response_us, int solver_status);

/* n periods passed without a control cycle (each counts as a miss). */
void rt_stats_skipped(rt_stats_t *s, uint64_t n);

/* Human-readable report into buf (always NUL-terminated); returns length. */
int rt_stats_format(const rt_stats_t *s, char *buf, int len);

/* One line, for the periodic console status. */
int rt_stats_line(const rt_stats_t *s, char *buf, int len);

#endif
