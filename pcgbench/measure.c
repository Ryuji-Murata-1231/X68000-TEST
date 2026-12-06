#include "measure.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

static int number(const char *s, unsigned *out)
{
    char *end;
    unsigned long n;
    if (!*s || *s == '-' || *s == '+') return 0;
    n = strtoul(s, &end, 10);
    if (*end || n > UINT_MAX) return 0;
    *out = (unsigned)n;
    return 1;
}

int parse_options(int argc, char **argv, struct options *out)
{
    int i;
    struct options o = {512, 128, 4, "PCGBENCH.CSV", 0};
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--check")) o.check = 1;
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) o.csv = argv[++i];
        else if ((!strcmp(argv[i], "--bytes") || !strcmp(argv[i], "--samples") ||
                  !strcmp(argv[i], "--tick-us")) && i + 1 < argc) {
            unsigned *p = !strcmp(argv[i], "--bytes") ? &o.bytes :
                !strcmp(argv[i], "--samples") ? &o.samples : &o.tick_us;
            if (!number(argv[++i], p)) return 0;
        } else return 0;
    }
    if (o.bytes < 128 || o.bytes > BENCH_MAX_BYTES || o.bytes % 128 ||
        !o.samples || o.samples > BENCH_MAX_SAMPLES ||
        (o.tick_us != 4 && o.tick_us != 16 && o.tick_us != 50) || !*o.csv) return 0;
    *out = o;
    return 1;
}

void summarize(const struct sample *samples, unsigned n, struct summary *out)
{
    unsigned i;
    struct summary s = {0, 0, UINT_MAX, 0, 0};
    for (i = 0; i < n; ++i) {
        if (samples[i].flags) { ++s.rejected; continue; }
        if (samples[i].copy_ticks < s.min) s.min = samples[i].copy_ticks;
        if (samples[i].copy_ticks > s.max) s.max = samples[i].copy_ticks;
        s.sum += samples[i].copy_ticks; ++s.count;
    }
    *out = s;
}

double mean_us(const struct summary *s, unsigned tick_us)
{
    return s->count ? (double)s->sum * tick_us / s->count : 0;
}

uint32_t wall_delta(uint32_t start, uint32_t end)
{
    return end >= start ? end - start : end + 8640000UL - start;
}
