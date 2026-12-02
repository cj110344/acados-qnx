#include "rtstats.h"

#include <math.h>
#include <string.h>

/* Bucket b covers [edge(b-1), edge(b)) with edge(b) = 2^(b/4) us, i.e. four
 * buckets per octave from 1 us up to 2^((RT_HIST_BINS-1)/4) us: ~2^31.75 us
 * (~58 min) for 128 bins. (With 64 bins the top edge was only ~55 ms, so
 * every longer latency was reported as 55109 us in the percentiles.) */
static double edge(int b) { return pow(2.0, b / 4.0); }

static int bucket(double us)
{
    int b;
    if (us < 1.0) return 0;
    b = (int)ceil(4.0 * log2(us));
    if (b >= RT_HIST_BINS) b = RT_HIST_BINS - 1;
    if (b < 0) b = 0;
    return b;
}

static void series_init(rt_series_t *r)
{
    memset(r, 0, sizeof *r);
    r->min = INFINITY;
    r->max = -INFINITY;
}

void rt_stats_init(rt_stats_t *s, double period_us)
{
    memset(s, 0, sizeof *s);
    series_init(&s->wakeup);
    series_init(&s->solve);
    series_init(&s->response);
    s->period_us = period_us;
}

void rt_series_add(rt_series_t *r, double us)
{
    r->n++;
    if (us < r->min) r->min = us;
    if (us > r->max) r->max = us;
    r->sum += us;
    r->sumsq += us * us;
    r->hist[bucket(us)]++;
}

double rt_series_mean(const rt_series_t *r) { return r->n ? r->sum / (double)r->n : 0.0; }

double rt_series_percentile(const rt_series_t *r, double pct)
{
    uint64_t target, acc = 0;
    int b;
    if (!r->n) return 0.0;
    target = (uint64_t)ceil(pct / 100.0 * (double)r->n);
    if (target < 1) target = 1;
    for (b = 0; b < RT_HIST_BINS; b++) {
        acc += r->hist[b];
        if (acc >= target) {
            double e = edge(b);
            return e < r->max ? e : r->max;
        }
    }
    return r->max;
}

void rt_stats_cycle(rt_stats_t *s, double wakeup_us, double solve_us, double response_us, int solver_status)
{
    s->cycles++;
    rt_series_add(&s->wakeup, wakeup_us);
    rt_series_add(&s->solve, solve_us);
    rt_series_add(&s->response, response_us);
    if (response_us > s->period_us) s->misses++;
    if (solver_status != 0 && solver_status != 2) s->solver_errors++;
}

void rt_stats_skipped(rt_stats_t *s, uint64_t n)
{
    s->skipped += n;
    s->misses += n;
}

static int series_row(char *buf, int len, const char *name, const rt_series_t *r)
{
    if (!r->n) return snprintf(buf, len, "  %-9s      -\n", name);
    return snprintf(buf, len, "  %-9s %9.1f %9.1f %9.1f %9.1f %9.1f\n", name, r->min, rt_series_mean(r),
                    rt_series_percentile(r, 99.0), rt_series_percentile(r, 99.9), r->max);
}

int rt_stats_format(const rt_stats_t *s, char *buf, int len)
{
    int n = 0;
    if (len <= 0) return 0;
    n += snprintf(buf + n, len - n, "cycles %llu  deadline misses %llu  solver errors %llu  period %.0f us\n",
                  (unsigned long long)s->cycles, (unsigned long long)s->misses,
                  (unsigned long long)s->solver_errors, s->period_us);
    if (n >= len) return len - 1;
    if (s->skipped) {
        n += snprintf(buf + n, len - n, "  (%llu of the misses are periods skipped while the controller could not run)\n",
                      (unsigned long long)s->skipped);
        if (n >= len) return len - 1;
    }
    n += snprintf(buf + n, len - n, "  %-9s %9s %9s %9s %9s %9s   (us)\n", "", "min", "mean", "p99", "p99.9", "max");
    if (n >= len) return len - 1;
    n += series_row(buf + n, len - n, "wakeup", &s->wakeup);
    if (n >= len) return len - 1;
    n += series_row(buf + n, len - n, "solve", &s->solve);
    if (n >= len) return len - 1;
    n += series_row(buf + n, len - n, "response", &s->response);
    if (n >= len) return len - 1;
    return n;
}

int rt_stats_line(const rt_stats_t *s, char *buf, int len)
{
    return snprintf(buf, len, "cycles %6llu | miss %llu | wakeup max %7.1f us | solve mean %6.1f max %7.1f us | response max %7.1f us",
                    (unsigned long long)s->cycles, (unsigned long long)s->misses, s->wakeup.n ? s->wakeup.max : 0.0,
                    rt_series_mean(&s->solve), s->solve.n ? s->solve.max : 0.0, s->response.n ? s->response.max : 0.0);
}
