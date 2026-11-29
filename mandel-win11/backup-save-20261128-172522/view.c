#include "view.h"
#include <math.h>

int view_size_valid(int width, int height)
{
    return width >= VIEW_MIN_SIZE && width <= VIEW_MAX_SIZE &&
           height >= VIEW_MIN_SIZE && height <= VIEW_MAX_SIZE &&
           (uint64_t)width * (uint64_t)height <= VIEW_MAX_PIXELS;
}

int view_valid(const struct mandel_view *view)
{
    const struct mandel_params *p = &view->params;
    double half_width, left, right, bottom, top, step;
    if (!view_size_valid(view->width, view->height) ||
        view->palette < 0 || view->palette >= VIEW_PALETTES ||
        !isfinite(p->real) || !isfinite(p->imag) ||
        !isfinite(p->radius) || p->radius <= 0 || p->limit < 1 ||
        !isfinite(p->escape_radius) || p->escape_radius <= 0 ||
        !isfinite(p->escape_radius * p->escape_radius) ||
        p->escape_radius * p->escape_radius == 0)
        return 0;
    half_width = p->radius * ((double)view->width / view->height);
    left = p->real - half_width;
    right = p->real + half_width;
    bottom = p->imag - p->radius;
    top = p->imag + p->radius;
    step = p->radius * (2.0 / view->height);
    return isfinite(left) && isfinite(right) && isfinite(bottom) && isfinite(top) &&
           isfinite(step) && left + step > left && right - step < right &&
           bottom + step > bottom && top - step < top;
}

void view_coordinate(const struct mandel_view *view, double x, double y,
                     double *real, double *imag)
{
    double unit = view->params.radius * (2.0 / view->height);
    *real = view->params.real + (x - 0.5 * view->width) * unit;
    *imag = view->params.imag + (0.5 * view->height - y) * unit;
}

int view_recenter(struct mandel_view *view, double x, double y)
{
    struct mandel_view next = *view;
    view_coordinate(view, x, y, &next.params.real, &next.params.imag);
    if (!view_valid(&next))
        return 0;
    *view = next;
    return 1;
}

int view_zoom(struct mandel_view *view, double x, double y, double factor)
{
    struct mandel_view next = *view;
    double real, imag, unit;
    if (!isfinite(factor) || factor <= 0)
        return 0;
    view_coordinate(view, x, y, &real, &imag);
    next.params.radius *= factor;
    unit = next.params.radius * (2.0 / next.height);
    next.params.real = real - (x - 0.5 * next.width) * unit;
    next.params.imag = imag - (0.5 * next.height - y) * unit;
    if (!view_valid(&next))
        return 0;
    *view = next;
    return 1;
}

double view_smooth_iteration(int iteration, double magnitude_squared)
{
    double smooth;
    if (iteration <= 0)
        return 0.0;
    /* Fall back to an integer for overflow or a user-specified R <= 1. */
    if (!isfinite(magnitude_squared) || magnitude_squared <= 1.0)
        return (double)iteration;
    smooth = iteration + 1.0 - log(0.5 * log(magnitude_squared)) / log(2.0);
    return isfinite(smooth) && smooth > 0 ? smooth : (double)iteration;
}

uint32_t view_color(double smooth, int palette)
{
    static const unsigned char colors[VIEW_PALETTES][7][3] = {
        {{5, 8, 32}, {20, 52, 128}, {34, 157, 197}, {170, 232, 219},
         {255, 237, 163}, {245, 117, 40}, {5, 8, 32}},
        {{24, 4, 57}, {97, 29, 141}, {219, 63, 99}, {255, 166, 63},
         {255, 243, 185}, {58, 122, 177}, {24, 4, 57}},
        {{15, 5, 45}, {38, 67, 201}, {26, 197, 210}, {114, 228, 74},
         {255, 208, 65}, {221, 36, 124}, {15, 5, 45}}
    };
    double t, blend;
    uint32_t channel[3];
    int segment, c;
    if (!isfinite(smooth) || smooth <= 0)
        return 0;
    if (palette < 0 || palette >= VIEW_PALETTES)
        palette = 0;
    t = fmod(0.075 * sqrt(smooth), 1.0) * 6.0;
    segment = (int)t;
    blend = t - segment;
    for (c = 0; c < 3; ++c)
        channel[c] = (uint32_t)(colors[palette][segment][c] * (1.0 - blend) +
                                colors[palette][segment + 1][c] * blend + 0.5);
    return (channel[0] << 16) | (channel[1] << 8) | channel[2];
}
