#include "view.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++failures; } } while (0)
static int compare_color(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    struct mandel_view view, original;
    double real, imag, anchor_real, anchor_imag, mag;
    uint32_t colors[4096];
    int i, palette, distinct;
    mandel_defaults(&view.params);
    view.width = 960; view.height = 540; view.palette = 0;
    CHECK(view_valid(&view));
    view_coordinate(&view, 480, 270, &real, &imag);
    CHECK(real == 0 && imag == 0);
    view_coordinate(&view, 0, 0, &real, &imag);
    CHECK(fabs(real + 16.0 / 9.0) < 1e-14 && imag == 1);
    view.width = view.height = 512;
    view_coordinate(&view, 0, 0, &real, &imag);
    CHECK(real == -1 && imag == 1); /* square view: no stretching */
    view_coordinate(&view, 257, 257, &real, &imag);
    CHECK(real == -imag); /* equal complex-plane distance per x/y pixel */
    original = view;
    view_coordinate(&view, 382.5, 126.5, &anchor_real, &anchor_imag);
    CHECK(view_zoom(&view, 382.5, 126.5, 0.8));
    CHECK(fabs(view.params.radius - 0.8) < 1e-15);
    view_coordinate(&view, 382.5, 126.5, &real, &imag);
    CHECK(fabs(real - anchor_real) < 1e-15 && fabs(imag - anchor_imag) < 1e-15);
    CHECK(view_zoom(&view, 382.5, 126.5, 1.25));
    CHECK(fabs(view.params.real) < 1e-15 && fabs(view.params.imag) < 1e-15 &&
          fabs(view.params.radius - 1) < 1e-15);
    view = original;
    CHECK(view_recenter(&view, 384, 128));
    CHECK(view.params.real == 0.5 && view.params.imag == 0.5);
    view = original;
    CHECK(!view_zoom(&view, 100, 100, 0));
    CHECK(!view_zoom(&view, 100, 100, INFINITY));
    CHECK(!view_size_valid(0, 540));
    CHECK(!view_size_valid(8193, 540));
    CHECK(!view_size_valid(8192, 8192));
    CHECK(view_size_valid(7680, 4320));
    view.params.radius = 1e-100; view.params.real = 1;
    CHECK(!view_valid(&view));
    CHECK(mandel_escape_sample(1, 0, 3, 2, NULL, &mag) == 3 && mag == 25);
    CHECK(mandel_escape_sample(0, 0, 500, 2, NULL, &mag) == 0 && mag == 0);
    CHECK(view_smooth_iteration(0, 0) == 0);
    CHECK(isfinite(view_smooth_iteration(1, INFINITY)));
    CHECK(isfinite(view_smooth_iteration(1, 0.25)));
    CHECK(fabs(view_smooth_iteration(3, 25) - 3.3134430772) < 1e-9);
    for (palette = 0; palette < VIEW_PALETTES; ++palette) {
        CHECK(view_color(0, palette) == 0);
        for (i = 0; i < 4096; ++i)
            colors[i] = view_color(1.0 + i * 0.1, palette);
        qsort(colors, 4096, sizeof(colors[0]), compare_color);
        distinct = 1;
        for (i = 1; i < 4096; ++i)
            if (colors[i] != colors[i - 1]) ++distinct;
        CHECK(distinct > 1000); /* far more than the legacy 192-color cycle */
    }
    if (failures) return 1;
    puts("All viewport, cursor zoom, recentering and smooth-color tests passed.");
    return 0;
}
