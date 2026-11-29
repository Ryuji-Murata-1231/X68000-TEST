#include "fractal.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>

static int at_end(const char *s)
{
    while (isspace((unsigned char)*s))
        ++s;
    return *s == '\0';
}

void mandel_defaults(struct mandel_params *p)
{
    p->real = 0.0;
    p->imag = 0.0;
    p->radius = 1.0;
    p->limit = 500;
    p->escape_radius = 2.0;
}

int mandel_parse_double(const char *text, double *out)
{
    char *end;
    double value;
    errno = 0;
    value = strtod(text, &end);
    if (end == text || !at_end(end) || errno == ERANGE || !isfinite(value))
        return 0;
    *out = value;
    return 1;
}

int mandel_parse_limit(const char *text, int *out)
{
    char *end;
    long value;
    errno = 0;
    value = strtol(text, &end, 10);
    if (end == text || !at_end(end) || errno == ERANGE ||
        value < 1 || value > INT_MAX)
        return 0;
    *out = (int)value;
    return 1;
}

const char *mandel_validate(const struct mandel_params *p)
{
    double half_width, left, right, bottom, top, dx, dy;
    if (!isfinite(p->real) || !isfinite(p->imag))
        return "Center coordinates must be finite.";
    if (!isfinite(p->radius) || p->radius <= 0.0)
        return "r must be nonzero (its absolute value is used).";
    if (p->limit < 1)
        return "n limit must be in 1..2147483647.";
    if (!isfinite(p->escape_radius) || p->escape_radius <= 0.0 ||
        !isfinite(p->escape_radius * p->escape_radius) ||
        p->escape_radius * p->escape_radius == 0.0)
        return "R must be positive and its square must be representable.";
    half_width = p->radius * (16.0 / 9.0);
    left = p->real - half_width;
    right = p->real + half_width;
    bottom = p->imag - p->radius;
    top = p->imag + p->radius;
    dx = half_width * (2.0 / (MANDEL_WIDTH - 1));
    dy = p->radius * (2.0 / (MANDEL_HEIGHT - 1));
    if (!isfinite(left) || !isfinite(right) ||
        !isfinite(bottom) || !isfinite(top) || !isfinite(dx) ||
        !(left + dx > left) || !(right - dx < right) ||
        !(bottom + dy > bottom) || !(top - dy < top))
        return "View exceeds double precision/range; increase r or move center.";
    return NULL;
}

void mandel_coordinate(const struct mandel_params *p, int x, int y,
                       double *real, double *imag)
{
    /* Include both ends; positive imaginary axis points up. */
    *real = p->real + (2.0 * x / (MANDEL_WIDTH - 1) - 1.0) *
            (p->radius * (16.0 / 9.0));
    *imag = p->imag + (1.0 - 2.0 * y / (MANDEL_HEIGHT - 1)) * p->radius;
}

int mandel_escape_sample(double real, double imag, int limit, double radius,
                         mandel_cancel_fn cancel, double *magnitude_squared)
{
    double zr = 0.0, zi = 0.0, zr2 = 0.0, zi2 = 0.0;
    double radius2 = radius * radius;
    int n;
    if (magnitude_squared != NULL)
        *magnitude_squared = 0.0;

    /* Skip the main cardioid and period-2 bulb, with a boundary margin.
       Only safe for escape radii >= 2. Avoid these shortcuts for small R. */
    if (radius >= 2.0 && real > -1.25 && real < 0.5 &&
        imag > -0.75 && imag < 0.75) {
        double y2 = imag * imag;
        double x = real - 0.25;
        double q = x * x + y2;
        if (q * (q + x) < 0.25 * y2 - 16.0 * DBL_EPSILON ||
            (real + 1.0) * (real + 1.0) + y2 <
                0.0625 - 16.0 * DBL_EPSILON)
            return 0;
    }

    for (n = 0; n < limit; ++n) {
        if ((n & 255) == 255 && cancel != NULL && cancel())
            return -1;
        zi = 2.0 * zr * zi + imag;
        zr = zr2 - zi2 + real;
        zr2 = zr * zr;
        zi2 = zi * zi;
        /* Test z_(n+1), including the final permitted iteration.
           Infinities from overflow necessarily exceed a finite R squared. */
        if (zr2 + zi2 > radius2) {
            if (magnitude_squared != NULL)
                *magnitude_squared = zr2 + zi2;
            return n + 1;
        }
    }
    return 0;
}

int mandel_escape(double real, double imag, int limit, double radius,
                  mandel_cancel_fn cancel)
{
    return mandel_escape_sample(real, imag, limit, radius, cancel, NULL);
}

unsigned short mandel_color(int iteration)
{
    unsigned int phase, ramp, red, green, blue;
    if (iteration == 0)
        return 0;
    /* 192-step repeating color wheel; native X68000 GGGGGRRRRRBBBBBI. */
    phase = ((unsigned int)iteration % 192U);
    ramp = (phase % 32U);
    red = green = blue = 0;
    switch (phase / 32U) {
    case 0: red = 31; green = ramp; break;
    case 1: red = 31 - ramp; green = 31; break;
    case 2: green = 31; blue = ramp; break;
    case 3: green = 31 - ramp; blue = 31; break;
    case 4: red = ramp; blue = 31; break;
    default: red = 31; blue = 31 - ramp; break;
    }
    return (unsigned short)((green << 11) | (red << 6) | (blue << 1) | 1U);
}
