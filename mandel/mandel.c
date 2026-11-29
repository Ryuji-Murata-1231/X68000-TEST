/* X68000 / Human68k, elf2x68k Newlib, MC68000 (no FPU required). */
#include "fractal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x68k/iocs.h>

static int previous_mode = -1;
static unsigned short scanline[MANDEL_WIDTH];
static double real_axis[MANDEL_WIDTH];

static void restore_screen(void)
{
    if (previous_mode >= 0) {
        _iocs_crtmod(previous_mode);
        previous_mode = -1;
        _iocs_b_curon();
    }
}

static int cancelled(void)
{
    while (_iocs_b_keysns()) {
        if ((_iocs_b_keyinp() & 0xff) == 27)
            return 1;
    }
    return 0;
}

/* 1 = line, 0 = EOF, -1 = overlong. Always consume the entire line. */
static int read_line(char *buffer, size_t size)
{
    int ch;
    char *newline;
    if (fgets(buffer, (int)size, stdin) == NULL)
        return 0;
    newline = strchr(buffer, '\n');
    if (newline != NULL) {
        *newline = '\0';
        return 1;
    }
    ch = getchar();
    if (ch == EOF || ch == '\n')
        return 1;
    while ((ch = getchar()) != '\n' && ch != EOF)
        ;
    return -1;
}

static int blank(const char *s)
{
    while (isspace((unsigned char)*s))
        ++s;
    return *s == '\0';
}

static int input_double(const char *label, double *value, int positive)
{
    char buffer[160];
    double candidate;
    int result;
    for (;;) {
        printf("%s [%.17g]: ", label, *value);
        fflush(stdout);
        result = read_line(buffer, sizeof(buffer));
        if (result == 0)
            return 0;
        if (result > 0 && blank(buffer))
            return 1;
        if (result > 0 && mandel_parse_double(buffer, &candidate) &&
            (!positive || candidate != 0.0)) {
            *value = positive ? fabs(candidate) : candidate;
            return 1;
        }
        puts("Invalid number. Use a finite decimal or scientific notation.");
    }
}

static int input_params(struct mandel_params *p)
{
    char buffer[160];
    const char *error;
    int result;
    for (;;) {
        if (!input_double("C(real)", &p->real, 0) ||
            !input_double("C(imag)", &p->imag, 0) ||
            !input_double("r (+/- half height)", &p->radius, 1))
            return 0;
        for (;;) {
            printf("n limit [%d]: ", p->limit);
            fflush(stdout);
            result = read_line(buffer, sizeof(buffer));
            if (result == 0)
                return 0;
            if (result > 0 && (blank(buffer) ||
                mandel_parse_limit(buffer, &p->limit)))
                break;
            puts("Enter an integer in 1..2147483647.");
        }
        if (!input_double("R (escape radius, positive)", &p->escape_radius, 0))
            return 0;
        error = mandel_validate(p);
        if (error == NULL)
            return 1;
        puts(error);
        puts("Please enter the parameters again.");
    }
}

static void print_params(const struct mandel_params *p)
{
    printf("C(real)=%.17g C(imag)=%.17g\nr=+/-%.17g n limit=%d R=%.17g\n",
           p->real, p->imag, p->radius, p->limit, p->escape_radius);
    puts("View: real=center +/- r*16/9; imag=center +/- r.");
    if (p->escape_radius < 2.0)
        puts("R < 2: bounded points may be classified as escaped.");
}

static int draw(const struct mandel_params *p)
{
    int x, y, iteration, aborted = 0;
    double real, imag;
    char status[80];

    /* Reuse each column coordinate instead of dividing per pixel. */
    for (x = 0; x < MANDEL_WIDTH; ++x)
        mandel_coordinate(p, x, 0, &real_axis[x], &imag);
    previous_mode = _iocs_crtmod(-1);
    if (previous_mode < 0) {
        fputs("Cannot query the current screen mode.\n", stderr);
        return 0;
    }
    /* IOCS CRT mode 12: 512x512, 65536 colors, 31 kHz. */
    _iocs_crtmod(12);
    _iocs_b_curoff();
    _iocs_b_clr_st();
    _iocs_g_clr_on();
    for (y = 0; y < MANDEL_HEIGHT; ++y) {
        mandel_coordinate(p, 0, y, &real, &imag);
        for (x = 0; x < MANDEL_WIDTH; ++x) {
            if ((x & 15) == 0 && cancelled()) {
                aborted = 1;
                break;
            }
            iteration = mandel_escape(real_axis[x], imag, p->limit,
                                       p->escape_radius, cancelled);
            if (iteration < 0) {
                aborted = 1;
                break;
            }
            scanline[x] = mandel_color(iteration);
        }
        if (aborted)
            break;
        /* GVRAM is supervisor-only. IOCS safely copies 1024 bytes from RAM.
           In 65536-color mode each pixel is one word, stride = 1024 bytes.
           This avoids ROM IOCS PUTGRM's 65536-color limitations. */
        _iocs_b_memset((void *)(0xc00000UL + (unsigned long)y *
                        MANDEL_WIDTH * 2UL), scanline, sizeof(scanline) - 1);
        if ((y & 7) == 0) {
            snprintf(status, sizeof(status), "Rendering %3d%% - ESC: stop",
                     (y + 1) * 100 / MANDEL_HEIGHT);
            _iocs_b_putmes(3, 0, 0, 40, status);
        }
    }
    _iocs_b_putmes(3, 0, 0, 50, aborted ?
                   "Stopped. Any key: parameters / exit" :
                   "Done. Any key: parameters / exit");
    _iocs_b_keyinp();
    restore_screen();
    puts(aborted ? "Rendering stopped." : "Rendering complete.");
    return 1;
}

static void usage(void)
{
    puts("Mandelbrot for X68000 - 512x512 / 65536 colors\n"
         "Usage: mandel [C_real C_imag r n_limit R]\n"
         "       mandel --check C_real C_imag r n_limit R\n"
         "No arguments: interactive input (Enter keeps the displayed value).\n"
         "Example: mandel -0.5 0 1.1 500 2\n"
         "--check validates parameters without graphics (usable in run68x).\n"
         "ESC stops rendering. Rendering uses software double precision.");
}

int main(int argc, char **argv)
{
    struct mandel_params p;
    const char *error;
    char answer[32];
    int offset = 1, check_only = 0, interactive;

    mandel_defaults(&p);
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--check") == 0) {
        check_only = 1;
        offset = 2;
    }
    interactive = argc == 1;
    if (!interactive) {
        if (argc != offset + 5 ||
            !mandel_parse_double(argv[offset], &p.real) ||
            !mandel_parse_double(argv[offset + 1], &p.imag) ||
            !mandel_parse_double(argv[offset + 2], &p.radius) ||
            !mandel_parse_limit(argv[offset + 3], &p.limit) ||
            !mandel_parse_double(argv[offset + 4], &p.escape_radius)) {
            usage();
            return 1;
        }
        p.radius = fabs(p.radius);
        error = mandel_validate(&p);
        if (error != NULL) {
            fprintf(stderr, "%s\n", error);
            return 1;
        }
    }
    if (check_only) {
        print_params(&p);
        puts("Parameters OK (graphics not started).");
        return 0;
    }
    if (atexit(restore_screen) != 0)
        return 1;
    puts("Mandelbrot - X68000 / Newlib / MC68000\n"
         "512x512, 65536 colors. ESC stops rendering.\n"
         "Software floating point: high iteration counts take time.");
    for (;;) {
        if (interactive && !input_params(&p))
            return 0;
        print_params(&p);
        if (!draw(&p))
            return 1;
        if (!interactive)
            return 0;
        printf("Enter new parameters? [y/N]: ");
        fflush(stdout);
        if (read_line(answer, sizeof(answer)) <= 0 ||
            (answer[0] != 'y' && answer[0] != 'Y'))
            return 0;
    }
}
