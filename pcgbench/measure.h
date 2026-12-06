#ifndef PCGBENCH_MEASURE_H
#define PCGBENCH_MEASURE_H
#include <stdint.h>
#define BENCH_BASELINE 32
#define BENCH_MAX_BYTES 4096
#define BENCH_MAX_SAMPLES 4096
#define FLAG_WRAP 1u
#define FLAG_OUTSIDE 2u
#define FLAG_DISP 4u
struct options { unsigned bytes, samples, tick_us; const char *csv; int check; };
struct sample { uint16_t copy_ticks, span_ticks, flags, start_active; };
struct summary { unsigned count, rejected, min, max; uint32_t sum; };
int parse_options(int argc, char **argv, struct options *out);
void summarize(const struct sample *samples, unsigned n, struct summary *out);
double mean_us(const struct summary *s, unsigned tick_us);
uint32_t wall_delta(uint32_t start, uint32_t end);
#endif
