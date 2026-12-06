#include <x68k/iocs.h>
#include <x68k/dos.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "measure.h"

#define B(a) (*(volatile uint8_t *)(a##UL))
#define W(a) (*(volatile uint16_t *)(a##UL))
#define TD_BIT 0x10u
#define DISP 0x0200u
#define PCG ((volatile uint16_t *)0xeb8000UL)
#define SPR ((volatile uint16_t *)0xeb0000UL)
#define PAL ((volatile uint16_t *)0xe82200UL)
#define CTRL ((volatile uint16_t *)0xeb0800UL)
#define POLL_LIMIT 2000000UL

extern void pcg_copy32(const void *, volatile void *, unsigned);
static uint32_t source[8192];
static uint16_t old_pcg[16384], old_spr[512], old_pal[256], old_ctrl[9];
static uint8_t saved_tcd, saved_tdd, saved_ier, saved_imr;
static int old_mode = -1, initial_mode, old_contrast, super_stack, in_super, timer_owned, video_saved, mode_changed, vc_saved;
static uint16_t old_vc[3];
static unsigned restore_bad;
static uint16_t control_on;
static const char *labels[3] = {"unsynced_DISP1", "vblank_DISP1", "vblank_DISP0"};

static uint16_t irq_lock(void)
{
    uint16_t sr;
    __asm__ volatile("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) : : "cc", "memory");
    return sr;
}
static void irq_restore(uint16_t sr)
{
    __asm__ volatile("move.w %0,%%sr" : : "d"(sr) : "cc", "memory");
}
static void timer_start(unsigned mode)
{
    B(0xe8801d) = saved_tcd & 0xf0;
    B(0xe88025) = 0; /* reload 256 */
    B(0xe8800d) = (uint8_t)~TD_BIT;
    B(0xe8801d) = (saved_tcd & 0xf0) | mode;
}
static void timer_stop(void) { B(0xe8801d) = saved_tcd & 0xf0; }

static void restore_hardware(void)
{
    unsigned i;
    uint16_t sr;
    if (in_super) {
        if (timer_owned) {
            sr = irq_lock();
            timer_stop();
            B(0xe8800d) = (uint8_t)~TD_BIT;
            B(0xe88025) = saved_tdd;
            B(0xe88009) = (B(0xe88009) & ~TD_BIT) | (saved_ier & TD_BIT);
            B(0xe88015) = (B(0xe88015) & ~TD_BIT) | (saved_imr & TD_BIT);
            B(0xe8801d) = saved_tcd;
            timer_owned = 0;
            irq_restore(sr);
        }
        if (video_saved) {
            W(0xeb0808) &= (uint16_t)~DISP;
            for (i = 0; i < 16384; ++i) PCG[i] = old_pcg[i];
            for (i = 0; i < 512; ++i) SPR[i] = old_spr[i];
            for (i = 0; i < 256; ++i) PAL[i] = old_pal[i];
            for (i = 0; i < 16384; ++i) restore_bad += PCG[i] != old_pcg[i];
            for (i = 0; i < 512; ++i) restore_bad += SPR[i] != old_spr[i];
            video_saved = 0;
        }
        if (mode_changed) { _iocs_crtmod(old_mode); mode_changed = 0; }
        if (vc_saved) {
            /* HIOCS may keep independent text/sprite enables across CRTMOD. */
            W(0xeb0808) &= (uint16_t)~DISP;
            for (i = 0; i < 9; ++i) if (i != 4) CTRL[i] = old_ctrl[i];
            CTRL[4] = old_ctrl[4];
            W(0xe82400) = old_vc[0]; W(0xe82500) = old_vc[1]; W(0xe82600) = old_vc[2];
            for (i = 0; i < 256; ++i) PAL[i] = old_pal[i];
            for (i = 0; i < 9; ++i) restore_bad += CTRL[i] != old_ctrl[i];
            restore_bad += W(0xe82400) != old_vc[0] || W(0xe82500) != old_vc[1] || W(0xe82600) != old_vc[2];
            for (i = 0; i < 256; ++i) restore_bad += PAL[i] != old_pal[i];
            restore_bad += (B(0xe8801d) != saved_tcd) || (B(0xe88025) != saved_tdd) || ((B(0xe88009) ^ saved_ier) & TD_BIT) ||
                           ((B(0xe88015) ^ saved_imr) & TD_BIT);
            _iocs_contrast(old_contrast);
            vc_saved = 0;
        }
        _dos_super(super_stack); in_super = 0;
    }
    if (old_mode >= 0) { _iocs_b_color(3); _iocs_b_clr_st(); _iocs_b_curon(); old_mode = -1; }
}

static const char *open_hardware(void)
{
    unsigned i;
    uint16_t sr;
    uint32_t timeout;
    old_mode = _iocs_crtmod(-1);
    initial_mode = old_mode;
    if (old_mode < 0) return "Cannot query IOCS CRT mode.";
    old_contrast = _iocs_contrast(-1);
    super_stack = _dos_super(0);
    if (super_stack < 0) return "Cannot enter supervisor mode.";
    in_super = 1;
    saved_tcd = B(0xe8801d); saved_tdd = B(0xe88025);
    saved_ier = B(0xe88009); saved_imr = B(0xe88015);
    if ((saved_tcd & 15) || ((B(0xe8800d) | B(0xe88011)) & TD_BIT))
        return "MFP Timer-D is in use. No timer settings changed.";
    old_vc[0] = W(0xe82400); old_vc[1] = W(0xe82500); old_vc[2] = W(0xe82600);
    for (i = 0; i < 256; ++i) old_pal[i] = PAL[i];
    for (i = 0; i < 9; ++i) old_ctrl[i] = CTRL[i];
    vc_saved = 1;
    if (_iocs_crtmod(12) < 0) return "Cannot set IOCS CRT mode 12.";
    mode_changed = 1;
    _iocs_b_curoff();
    /* PCG/sprite RAM is disconnected in some original CRT modes. */
    for (i = 0; i < 16384; ++i) old_pcg[i] = PCG[i];
    for (i = 0; i < 512; ++i) old_spr[i] = SPR[i];
    video_saved = 1;
    sr = irq_lock();
    B(0xe88015) = saved_imr & ~TD_BIT; /* pending flag enabled, IRQ masked */
    B(0xe88009) = saved_ier | TD_BIT;
    timer_owned = 1;
    timer_start(1); /* 1 us: test the underflow latch, not CPU frequency. */
    timeout = POLL_LIMIT;
    while (!(B(0xe8800d) & TD_BIT) && --timeout) { }
    timer_stop(); B(0xe8800d) = (uint8_t)~TD_BIT;
    irq_restore(sr);
    if (!timeout) return "MFP Timer-D underflow latch did not respond.";
    _iocs_sp_init();
    W(0xeb0808) &= (uint16_t)~DISP;
    for (i = 0; i < 16384; ++i) PCG[i] = ((uint16_t *)source)[i];
    for (i = 0; i < 16; ++i) PAL[16 + i] = (uint16_t)((i * 2) << 6 | (i * 2) << 11 | (i * 2) << 1);
    for (i = 0; i < 128; ++i) {
        SPR[i * 4] = (uint16_t)(32 + i % 16 * 28);
        SPR[i * 4 + 1] = (uint16_t)(32 + i / 16 * 56);
        SPR[i * 4 + 2] = 0x0100; /* palette 1, PCG 0 */
        SPR[i * 4 + 3] = 3;
    }
    _iocs_sp_on();
    W(0xe82600) |= 0x0040; /* make the sprite plane visible */
    control_on = W(0xeb0808) | DISP;
    W(0xeb0808) = control_on;
    _iocs_b_putmes(3, 0, 0, 62, "PCG BENCH / mode12 / 128 sprites / ESC stops");
    return NULL;
}

static int wait_blank_edge(void)
{
    uint32_t n = POLL_LIMIT;
    while (!(B(0xe88001) & 0x10) && --n) { }
    if (!n) return 0;
    n = POLL_LIMIT;
    while ((B(0xe88001) & 0x10) && --n) { }
    return n != 0;
}

static struct sample take_sample(unsigned condition, unsigned blocks, unsigned tick_us)
{
    struct sample result = {0, 0, 0, 0};
    unsigned mode = tick_us == 4 ? 3 : tick_us == 16 ? 5 : 7;
    uint16_t sr = irq_lock();
    uint8_t t0, t1, t2, t3, start, end, wrapped;
    start = B(0xe88001) & 0x10;
    result.start_active = start != 0;
    if (condition && start) { result.flags = FLAG_OUTSIDE; irq_restore(sr); return result; }
    timer_start(mode);
    t0 = B(0xe88025);
    if (condition == 2) W(0xeb0808) = control_on & ~DISP;
    if ((W(0xeb0808) & DISP) != (condition == 2 ? 0 : DISP)) result.flags |= FLAG_DISP;
    t1 = B(0xe88025);
    pcg_copy32(source, (volatile void *)0xeb8000UL, blocks);
    t2 = B(0xe88025);
    if (condition == 2) W(0xeb0808) = control_on;
    t3 = B(0xe88025);
    end = B(0xe88001) & 0x10;
    wrapped = B(0xe8800d) & TD_BIT; /* read BEFORE stopping Timer-D */
    timer_stop();
    if (wrapped) result.flags |= FLAG_WRAP;
    if (condition && end) result.flags |= FLAG_OUTSIDE;
    if ((W(0xeb0808) & DISP) != DISP) result.flags |= FLAG_DISP;
    result.copy_ticks = (uint8_t)(t1 - t2);
    result.span_ticks = (uint8_t)(t0 - t3);
    irq_restore(sr);
    return result;
}

static unsigned readback(unsigned bytes)
{
    unsigned i, bad = 0;
    W(0xeb0808) = control_on & ~DISP;
    for (i = 0; i < bytes / 2; ++i) bad += PCG[i] != ((uint16_t *)source)[i];
    W(0xeb0808) = control_on;
    return bad;
}

int main(int argc, char **argv)
{
    struct options options;
    struct sample *samples, baseline[3][BENCH_BASELINE];
    struct summary sums[3], empty[3];
    unsigned done[3] = {0}, base_done[3] = {0}, bad[3] = {0};
    uint32_t elapsed[3] = {0};
    const char *error = NULL;
    unsigned c, i, status = 0;
    FILE *csv;
    if (!parse_options(argc, argv, &options)) {
        puts("Usage: PCGBENCH [--bytes 128..4096 (multiple of128)] [--samples 1..4096]\n"
             "                [--tick-us 4|16|50] [--csv FILE] [--check]\n"
             "Default: 512 bytes, 128 samples per condition, 4 us timer tick.\n"
             "--check validates arguments only (safe in run68x). Timer-D must be unused.");
        return 1;
    }
    if (options.check) {
        printf("Parameters OK: bytes=%u samples=%u tick_us=%u csv=%s\n",
               options.bytes, options.samples, options.tick_us, options.csv);
        return 0;
    }
    samples = calloc((size_t)options.samples * 3, sizeof(*samples));
    if (!samples) { puts("Not enough memory."); return 1; }
    for (i = 0; i < 8192; ++i) source[i] = 0x12345678UL ^ (i * 0x11111111UL);
    puts("PCG benchmark: transfer time excludes VBLANK wait; ESC stops.");
    error = open_hardware();
    if (!error) for (c = 0; c < 3 && !error; ++c) {
        uint32_t started = 0;
        char message[64];
        snprintf(message, sizeof(message), "Case %u: %s / %u bytes", c + 1, labels[c], options.bytes);
        _iocs_b_putmes(3, 0, 2, 62, message);
        for (i = 0; i < BENCH_BASELINE + options.samples; ++i) {
            struct sample s;
            if (i == BENCH_BASELINE) started = (uint32_t)_iocs_ontime().sec;
            if (_iocs_bitsns(0) & 2) { error = "Interrupted by ESC."; break; }
            if (c && !wait_blank_edge()) { error = "V-DISP edge timeout."; break; }
            s = take_sample(c, i < BENCH_BASELINE ? 0 : options.bytes / 32, options.tick_us);
            if (i < BENCH_BASELINE) baseline[c][base_done[c]++] = s;
            else samples[c * options.samples + done[c]++] = s;
        }
        if (done[c]) elapsed[c] = wall_delta(started, (uint32_t)_iocs_ontime().sec);
        bad[c] = readback(options.bytes);
    }
    restore_hardware();
    printf("PCGBENCH mode=12, 128 visible sprites, MOVE.L x8 + DBRA, bytes=%u, samples=%u\n",
           options.bytes, options.samples);
    printf("Timer-D: 4 MHz / %u, tick=%u us, limit=%u us. IRQs masked only per sample.\n",
           options.tick_us * 4, options.tick_us, options.tick_us * 256);
    puts("VBLANK = GPIP bit4 low. Span includes DISP switching. Baseline = zero-byte call.");
    if (error) { printf("STOP: %s\n", error); status = 1; }
    if (restore_bad) status = 1;
    printf("Restore mismatches (PCG/sprites/palette/video/Timer-D): %u\n", restore_bad);
    printf("Saved video: mode=%d contrast=%d VC=%04x/%04x/%04x text_palette=%04x/%04x/%04x/%04x\n",
           initial_mode, old_contrast, old_vc[0], old_vc[1], old_vc[2], old_pal[0], old_pal[1], old_pal[2], old_pal[3]);
    csv = fopen(options.csv, "w");
    if (!csv) { printf("Cannot write %s\n", options.csv); status = 1; }
    if (csv) fprintf(csv, "case,kind,index,bytes,tick_us,copy_ticks,span_ticks,start_active,flags\n");
    for (c = 0; c < 3; ++c) {
        double span = 0, net;
        unsigned wraps = 0, outside = 0, disp = 0, active = 0;
        summarize(samples + c * options.samples, done[c], &sums[c]);
        summarize(baseline[c], base_done[c], &empty[c]);
        for (i = 0; i < done[c]; ++i) {
            struct sample s = samples[c * options.samples + i];
            wraps += !!(s.flags & FLAG_WRAP); outside += !!(s.flags & FLAG_OUTSIDE);
            disp += !!(s.flags & FLAG_DISP); active += s.start_active;
            if (!s.flags) span += s.span_ticks * options.tick_us;
        }
        net = mean_us(&sums[c], options.tick_us) - mean_us(&empty[c], options.tick_us);
        printf("%u %s: valid=%u/%u rejected=%u wrap=%u outside=%u disp_bad=%u readback_bad=%u\n",
               c + 1, labels[c], sums[c].count, done[c], sums[c].rejected, wraps, outside, disp, bad[c]);
        if (sums[c].count && empty[c].count) {
            printf("  copy_raw=%.3f us, baseline=%.3f us (%u/%u), net_est=%.3f us\n",
                   mean_us(&sums[c], options.tick_us), mean_us(&empty[c], options.tick_us),
                   empty[c].count, base_done[c], net);
            printf("  raw_min=%u raw_max=%u us, span_raw=%.3f us, wall=%lu cs, active_starts=%u\n",
                   sums[c].min * options.tick_us, sums[c].max * options.tick_us,
                   span / sums[c].count, (unsigned long)elapsed[c], active);
        } else puts("  INVALID: no valid transfer/baseline samples; no speed claim.");
        if (done[c] != options.samples || sums[c].rejected || empty[c].rejected || bad[c] ||
            !sums[c].count || !empty[c].count || net <= 0) status = 1;
        if (csv) for (i = 0; i < base_done[c] + done[c]; ++i) {
            int is_base = i < base_done[c];
            struct sample s = is_base ? baseline[c][i] : samples[c * options.samples + i - base_done[c]];
            fprintf(csv, "%s,%s,%u,%u,%u,%u,%u,%u,%u\n", labels[c], is_base ? "baseline" : "transfer",
                    is_base ? i : i - base_done[c], is_base ? 0 : options.bytes, options.tick_us,
                    s.copy_ticks, s.span_ticks, s.start_active, s.flags);
        }
    }
    if (!status) {
        double first = mean_us(&sums[0], options.tick_us) - mean_us(&empty[0], options.tick_us);
        double second = mean_us(&sums[1], options.tick_us) - mean_us(&empty[1], options.tick_us);
        double third = mean_us(&sums[2], options.tick_us) - mean_us(&empty[2], options.tick_us);
        printf("Net ratios: case2/case1=%.4f, case3/case1=%.4f, case3/case2=%.4f\n",
               second / first, third / first, third / second);
    } else puts("Some measurements invalid/incomplete; ratios suppressed. Reduce bytes or use a larger tick.");
    if (csv) { if (fclose(csv)) status = 1; else printf("Raw samples: %s\n", options.csv); }
    puts("Mode, PCG, sprite registers/palette and Timer-D settings restored.\n"
         "Emulator timings are not proof of real-hardware PCG wait states.");
    free(samples);
    return (int)status;
}
