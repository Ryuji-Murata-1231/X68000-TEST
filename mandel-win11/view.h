#ifndef MANDEL_VIEW_H
#define MANDEL_VIEW_H
#include <stdint.h>
#include "fractal.h"

#define VIEW_MIN_SIZE 160
#define VIEW_MAX_SIZE 8192
#define VIEW_MAX_PIXELS (32U * 1024U * 1024U)
#define VIEW_PALETTES 3

struct mandel_view {
    struct mandel_params params;
    int width, height, palette;
};

int view_size_valid(int width, int height);
int view_valid(const struct mandel_view *view);
/* x/y are continuous client coordinates; render pixel centers at x+.5,y+.5. */
void view_coordinate(const struct mandel_view *view, double x, double y,
                     double *real, double *imag);
int view_recenter(struct mandel_view *view, double x, double y);
int view_zoom(struct mandel_view *view, double x, double y, double factor);
double view_smooth_iteration(int iteration, double magnitude_squared);
uint32_t view_color(double smooth_iteration, int palette);
#endif
