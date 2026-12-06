#include "measure.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    struct options o;
    struct summary s;
    struct sample rows[] = {{5, 7, 0, 1}, {200, 201, FLAG_WRAP, 0}, {9, 10, 0, 0}, {40, 50, FLAG_OUTSIDE, 0}};
    char *defaults[] = {"pcgbench"};
    char *valid[] = {"pcgbench", "--bytes", "1024", "--samples", "64", "--tick-us", "16", "--check"};
    char *bad[] = {"pcgbench", "--bytes", "129"};
    char *huge[] = {"pcgbench", "--samples", "9999999999999999999999999999"};
    assert(parse_options(1, defaults, &o) && o.bytes == 512 && o.samples == 128 && o.tick_us == 4);
    assert(parse_options(8, valid, &o) && o.bytes == 1024 && o.tick_us == 16 && o.check);
    assert(!parse_options(3, bad, &o));
    assert(!parse_options(3, huge, &o));
    summarize(rows, 4, &s);
    assert(s.count == 2 && s.rejected == 2 && s.min == 5 && s.max == 9 && s.sum == 14);
    assert(mean_us(&s, 4) == 28);
    summarize(rows, 0, &s);
    assert(s.count == 0 && mean_us(&s, 4) == 0);
    assert(wall_delta(8639998, 3) == 5 && wall_delta(100, 104) == 4);
    puts("PCG argument, rejected-sample, average and clock-wrap tests passed.");
    return 0;
}
