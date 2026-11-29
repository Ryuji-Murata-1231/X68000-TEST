#ifndef FRACTAL_H
#define FRACTAL_H

#define MANDEL_WIDTH 512
#define MANDEL_HEIGHT 512

struct mandel_params {
    double real, imag, radius;
    int limit;
    double escape_radius;
};

typedef int (*mandel_cancel_fn)(void);

void mandel_defaults(struct mandel_params *p);
int mandel_parse_double(const char *text, double *out);
int mandel_parse_limit(const char *text, int *out);
const char *mandel_validate(const struct mandel_params *p);
void mandel_coordinate(const struct mandel_params *p, int x, int y,
                       double *real, double *imag);
/* 0: bounded through z_limit; >0: first escaping iteration; -1: cancelled. */
int mandel_escape(double real, double imag, int limit, double radius,
                  mandel_cancel_fn cancel);
/* Also returns |z|^2 at the first escaping iteration for smooth coloring. */
int mandel_escape_sample(double real, double imag, int limit, double radius,
                         mandel_cancel_fn cancel, double *magnitude_squared);
unsigned short mandel_color(int iteration);

#endif
