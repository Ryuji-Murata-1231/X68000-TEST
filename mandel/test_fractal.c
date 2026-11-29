#include "fractal.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { \
    printf("FAIL line %d: %s\n", __LINE__, #condition); ++failures; \
} } while (0)

static int cancel_now(void) { return 1; }

/* Independent, deliberately unoptimized recurrence for comparison. */
static int reference(double cr, double ci, int limit, double radius)
{
    double zr = 0, zi = 0;
    int n;
    for (n = 0; n < limit; ++n) {
        double next = zr * zr - zi * zi + cr;
        zi = 2 * zr * zi + ci;
        zr = next;
        if (zr * zr + zi * zi > radius * radius)
            return n + 1;
    }
    return 0;
}

int main(void)
{
    struct mandel_params p;
    double number, real, imag;
    int limit, x, y;
    mandel_defaults(&p);
    CHECK(mandel_validate(&p) == NULL);
    CHECK(mandel_escape(0, 0, 500, 2, NULL) == 0);
    CHECK(mandel_escape(-1, 0, 500, 2, NULL) == 0);
    CHECK(mandel_escape(-2, 0, 500, 2, NULL) == 0);
    CHECK(mandel_escape(2, 0, 1, 2, NULL) == 0); /* strict > R */
    CHECK(mandel_escape(2, 0, 2, 2, NULL) == 2); /* escape at limit */
    CHECK(mandel_escape(1, 0, 3, 2, NULL) == 3);
    CHECK(mandel_escape(3, 0, 500, 2, NULL) == 1);
    CHECK(mandel_escape(-1, 0, 500, 0.5, NULL) == 1);
    CHECK(mandel_escape(-2, 0, 500, 2, cancel_now) == -1);
    for (y = -10; y <= 10; ++y)
        for (x = -20; x <= 10; ++x) {
            CHECK(mandel_escape(x / 10.0, y / 10.0, 80, 2, NULL) ==
                  reference(x / 10.0, y / 10.0, 80, 2));
            CHECK(mandel_escape(x / 10.0, y / 10.0, 80, 0.75, NULL) ==
                  reference(x / 10.0, y / 10.0, 80, 0.75));
        }
    mandel_coordinate(&p, 0, 0, &real, &imag);
    CHECK(fabs(real + 16.0 / 9.0) < 1e-14 && imag == 1.0);
    mandel_coordinate(&p, 511, 511, &real, &imag);
    CHECK(fabs(real - 16.0 / 9.0) < 1e-14 && imag == -1.0);
    CHECK(mandel_parse_double(" -7.46684956561724e-1 ", &number));
    CHECK(!mandel_parse_double("NaN", &number));
    CHECK(!mandel_parse_double("Inf", &number));
    CHECK(!mandel_parse_double("1.0junk", &number));
    CHECK(!mandel_parse_double("", &number));
    CHECK(!mandel_parse_double("1e999", &number));
    CHECK(mandel_parse_limit("500", &limit) && limit == 500);
    CHECK(mandel_parse_limit("2147483647", &limit) && limit == INT_MAX);
    CHECK(!mandel_parse_limit("2147483648", &limit));
    CHECK(!mandel_parse_limit("0", &limit));
    CHECK(!mandel_parse_limit("-2", &limit));
    CHECK(!mandel_parse_limit("1.5", &limit));
    p.radius = 0;
    CHECK(mandel_validate(&p) != NULL);
    p.radius = 1e-100;
    p.real = 1;
    CHECK(mandel_validate(&p) != NULL);
    mandel_defaults(&p);
    p.escape_radius = 0;
    CHECK(mandel_validate(&p) != NULL);
    mandel_defaults(&p);
    p.real = -1.35814260283019;
    p.imag = -0.0390835766633972;
    p.radius = 0.000000000139698386;
    p.limit = 18868;
    CHECK(mandel_validate(&p) == NULL);
    CHECK(mandel_color(0) == 0);
    for (x = 1; x <= 192; ++x)
        CHECK(mandel_color(x) != 0);
    if (failures) {
        printf("%d test(s) failed.\n", failures);
        return 1;
    }
    puts("All Mandelbrot tests passed (recurrence, limits, coordinates, input).");
    return 0;
}
