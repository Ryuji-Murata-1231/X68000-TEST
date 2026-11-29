#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <commctrl.h>
#include <process.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "fractal.h"
#include "resource.h"

#define WM_RENDER_PROGRESS (WM_APP + 1)
#define WM_RENDER_DONE (WM_APP + 2)
#define PIXELS (MANDEL_WIDTH * MANDEL_HEIGHT)

static struct {
    HINSTANCE instance;
    HWND parameters, drawing;
    HANDLE thread;
    int busy, closing;
    volatile LONG cancel;
    SRWLOCK image_lock;
    uint32_t image[PIXELS];
    struct mandel_params job;
    LARGE_INTEGER started, frequency;
} app;

static const wchar_t drawing_class[] = L"MandelbrotWin11Drawing";

static int is_cancelled(void)
{
    return InterlockedCompareExchange(&app.cancel, 0, 0) != 0;
}

static void status_text(const wchar_t *text)
{
    SetDlgItemTextW(app.parameters, IDC_STATUS, text);
}

static uint32_t rgb_color(int iteration)
{
    unsigned short color = mandel_color(iteration);
    uint32_t red = ((color >> 6) & 31U) * 255U / 31U;
    uint32_t green = ((color >> 11) & 31U) * 255U / 31U;
    uint32_t blue = ((color >> 1) & 31U) * 255U / 31U;
    /* A 32-bit BI_RGB DIB stores bytes B, G, R, unused. */
    return (red << 16) | (green << 8) | blue;
}

static unsigned __stdcall render_thread(void *unused)
{
    double axis[MANDEL_WIDTH], imag, ignored;
    uint32_t row[MANDEL_WIDTH];
    int x, y, iteration, stopped = 0;
    (void)unused;
    for (x = 0; x < MANDEL_WIDTH; ++x)
        mandel_coordinate(&app.job, x, 0, &axis[x], &imag);
    for (y = 0; y < MANDEL_HEIGHT; ++y) {
        mandel_coordinate(&app.job, 0, y, &ignored, &imag);
        for (x = 0; x < MANDEL_WIDTH; ++x) {
            if ((x & 15) == 0 && is_cancelled()) {
                stopped = 1;
                break;
            }
            iteration = mandel_escape(axis[x], imag, app.job.limit,
                                       app.job.escape_radius, is_cancelled);
            if (iteration < 0) {
                stopped = 1;
                break;
            }
            row[x] = rgb_color(iteration);
        }
        if (stopped)
            break;
        AcquireSRWLockExclusive(&app.image_lock);
        memcpy(app.image + y * MANDEL_WIDTH, row, sizeof(row));
        ReleaseSRWLockExclusive(&app.image_lock);
        if ((y & 7) == 7 || y == MANDEL_HEIGHT - 1)
            PostMessageW(app.parameters, WM_RENDER_PROGRESS, (WPARAM)(y + 1), 0);
    }
    /* No worker sends synchronous messages: the UI may wait during close. */
    PostMessageW(app.parameters, WM_RENDER_DONE, (WPARAM)stopped, (LPARAM)y);
    return 0;
}

static void stop_rendering(void)
{
    if (app.busy) {
        InterlockedExchange(&app.cancel, 1);
        EnableWindow(GetDlgItem(app.parameters, IDC_STOP), FALSE);
        status_text(L"中断しています…");
    }
}

static void close_app(void)
{
    if (app.closing)
        return;
    app.closing = 1;
    InterlockedExchange(&app.cancel, 1);
    if (app.thread != NULL) {
        WaitForSingleObject(app.thread, INFINITE);
        CloseHandle(app.thread);
        app.thread = NULL;
    }
    if (app.drawing != NULL)
        DestroyWindow(app.drawing);
    if (app.parameters != NULL)
        DestroyWindow(app.parameters);
    PostQuitMessage(0);
}

static void set_number(int control, double value)
{
    wchar_t text[80];
    swprintf(text, 80, L"%.17g", value);
    SetDlgItemTextW(app.parameters, control, text);
}

static void set_fields(const struct mandel_params *p)
{
    wchar_t text[40];
    set_number(IDC_CREAL, p->real);
    set_number(IDC_CIMAG, p->imag);
    set_number(IDC_RADIUS, p->radius);
    set_number(IDC_ESCAPE, p->escape_radius);
    swprintf(text, 40, L"%d", p->limit);
    SetDlgItemTextW(app.parameters, IDC_LIMIT, text);
}

static int get_ascii(int control, char text[640])
{
    wchar_t wide[160];
    GetDlgItemTextW(app.parameters, control, wide, 160);
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1,
                               text, 640, NULL, NULL) > 0;
}

static int input_error(int control, const wchar_t *message)
{
    MessageBoxW(app.parameters, message, L"入力を確認してください", MB_OK | MB_ICONWARNING);
    SetFocus(GetDlgItem(app.parameters, control));
    SendDlgItemMessageW(app.parameters, control, EM_SETSEL, 0, -1);
    return 0;
}

static int get_number(int control, double *value, const wchar_t *message)
{
    char text[640];
    if (!get_ascii(control, text) || !mandel_parse_double(text, value))
        return input_error(control, message);
    return 1;
}

static int get_parameters(struct mandel_params *p)
{
    char text[640];
    if (!get_number(IDC_CREAL, &p->real, L"C(real) に有限の数値を入力してください。") ||
        !get_number(IDC_CIMAG, &p->imag, L"C(imag) に有限の数値を入力してください。") ||
        !get_number(IDC_RADIUS, &p->radius, L"r に0以外の数値を入力してください。"))
        return 0;
    p->radius = fabs(p->radius);
    if (p->radius == 0.0)
        return input_error(IDC_RADIUS, L"r は0にできません。中心からの縦方向の半幅を指定してください。");
    if (!get_ascii(IDC_LIMIT, text) || !mandel_parse_limit(text, &p->limit))
        return input_error(IDC_LIMIT, L"n limit は1～2147483647の整数で指定してください。");
    if (!get_number(IDC_ESCAPE, &p->escape_radius, L"R に正の数値を入力してください。"))
        return 0;
    if (p->escape_radius <= 0.0 || !isfinite(p->escape_radius * p->escape_radius) ||
        p->escape_radius * p->escape_radius == 0.0)
        return input_error(IDC_ESCAPE, L"R は正の数で、Rの2乗が倍精度で表せる範囲にしてください。");
    if (mandel_validate(p) != NULL)
        return input_error(IDC_RADIUS, L"表示範囲が倍精度の範囲を超えているか、拡大しすぎています。\n中心を調整するか、rを大きくしてください。");
    return 1;
}

static void controls_busy(int busy)
{
    EnableWindow(GetDlgItem(app.parameters, IDC_RENDER), !busy);
    EnableWindow(GetDlgItem(app.parameters, IDC_DEFAULTS), !busy);
    EnableWindow(GetDlgItem(app.parameters, IDC_OVERVIEW), !busy);
    EnableWindow(GetDlgItem(app.parameters, IDC_STOP), busy);
}

static void start_rendering(void)
{
    struct mandel_params candidate;
    wchar_t description[240];
    int i;
    if (app.busy || !get_parameters(&candidate))
        return;
    app.job = candidate;
    InterlockedExchange(&app.cancel, 0);
    AcquireSRWLockExclusive(&app.image_lock);
    for (i = 0; i < PIXELS; ++i)
        app.image[i] = 0x00151b25U;
    ReleaseSRWLockExclusive(&app.image_lock);
    SendDlgItemMessageW(app.parameters, IDC_PROGRESS, PBM_SETPOS, 0, 0);
    swprintf(description, 240, L"実部: %.12g ～ %.12g\n虚部: %.12g ～ %.12g",
             candidate.real - candidate.radius * (16.0 / 9.0),
             candidate.real + candidate.radius * (16.0 / 9.0),
             candidate.imag - candidate.radius, candidate.imag + candidate.radius);
    SetDlgItemTextW(app.parameters, IDC_VIEW_INFO, description);
    status_text(L"描画中 0% — ESCで中断");
    InvalidateRect(app.drawing, NULL, FALSE);
    ShowWindow(app.drawing, SW_SHOW);
    QueryPerformanceCounter(&app.started);
    app.busy = 1;
    controls_busy(1);
    app.thread = (HANDLE)_beginthreadex(NULL, 0, render_thread, NULL, 0, NULL);
    if (app.thread == NULL) {
        app.busy = 0;
        controls_busy(0);
        status_text(L"描画を開始できませんでした。");
        MessageBoxW(app.parameters, L"計算用スレッドを作成できませんでした。", L"エラー", MB_OK | MB_ICONERROR);
    }
}

static void render_done(int stopped, int rows)
{
    wchar_t text[160];
    LARGE_INTEGER finished;
    double elapsed;
    if (!app.busy)
        return;
    WaitForSingleObject(app.thread, INFINITE);
    CloseHandle(app.thread);
    app.thread = NULL;
    app.busy = 0;
    controls_busy(0);
    QueryPerformanceCounter(&finished);
    elapsed = (double)(finished.QuadPart - app.started.QuadPart) / app.frequency.QuadPart;
    swprintf(text, 160, stopped ? L"中断しました — %d / 512 行、%.3f 秒" :
                                 L"描画完了 — %d / 512 行、%.3f 秒", rows, elapsed);
    status_text(text);
    SendDlgItemMessageW(app.parameters, IDC_PROGRESS, PBM_SETPOS, rows, 0);
    InvalidateRect(app.drawing, NULL, FALSE);
}

static INT_PTR CALLBACK parameters_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (message) {
    case WM_INITDIALOG: {
        struct mandel_params defaults;
        int control;
        app.parameters = window;
        for (control = IDC_CREAL; control <= IDC_ESCAPE; ++control)
            SendDlgItemMessageW(window, control, EM_SETLIMITTEXT, 150, 0);
        SendDlgItemMessageW(window, IDC_PROGRESS, PBM_SETRANGE32, 0, MANDEL_HEIGHT);
        mandel_defaults(&defaults);
        set_fields(&defaults);
        controls_busy(0);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDOK:
        case IDC_RENDER:
            start_rendering();
            return TRUE;
        case IDCANCEL:
        case IDC_STOP:
            stop_rendering();
            return TRUE;
        case IDC_DEFAULTS:
        case IDC_OVERVIEW: {
            struct mandel_params defaults;
            if (app.busy)
                return TRUE;
            mandel_defaults(&defaults);
            if (LOWORD(wp) == IDC_OVERVIEW) {
                defaults.real = -0.5;
                defaults.radius = 1.1;
            }
            set_fields(&defaults);
            start_rendering();
            return TRUE;
        }
        }
        break;
    case WM_RENDER_PROGRESS: {
        wchar_t text[100];
        swprintf(text, 100, L"描画中 %u%% — ESCで中断", (unsigned)wp * 100U / MANDEL_HEIGHT);
        if (!is_cancelled())
            status_text(text);
        SendDlgItemMessageW(window, IDC_PROGRESS, PBM_SETPOS, wp, 0);
        InvalidateRect(app.drawing, NULL, FALSE);
        return TRUE;
    }
    case WM_RENDER_DONE:
        render_done((int)wp, (int)lp);
        return TRUE;
    case WM_CLOSE:
        close_app();
        return TRUE;
    }
    return FALSE;
}

static LRESULT CALLBACK drawing_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        RECT rect;
        BITMAPINFO bitmap = {0};
        HDC dc = BeginPaint(window, &paint);
        HBRUSH background = CreateSolidBrush(RGB(14, 18, 26));
        int side, x, y;
        GetClientRect(window, &rect);
        FillRect(dc, &rect, background);
        DeleteObject(background);
        side = (int)(rect.right < rect.bottom ? rect.right : rect.bottom);
        x = ((int)rect.right - side) / 2;
        y = ((int)rect.bottom - side) / 2;
        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap.bmiHeader.biWidth = MANDEL_WIDTH;
        bitmap.bmiHeader.biHeight = -MANDEL_HEIGHT;
        bitmap.bmiHeader.biPlanes = 1;
        bitmap.bmiHeader.biBitCount = 32;
        bitmap.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(dc, COLORONCOLOR);
        AcquireSRWLockShared(&app.image_lock);
        StretchDIBits(dc, x, y, side, side, 0, 0, MANDEL_WIDTH, MANDEL_HEIGHT,
                      app.image, &bitmap, DIB_RGB_COLORS, SRCCOPY);
        ReleaseSRWLockShared(&app.image_lock);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            stop_rendering();
            return 0;
        }
        break;
    case WM_DPICHANGED: {
        const RECT *suggested = (const RECT *)lp;
        SetWindowPos(window, NULL, suggested->left, suggested->top,
                     suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *limits = (MINMAXINFO *)lp;
        UINT dpi = GetDpiForWindow(window);
        limits->ptMinTrackSize.x = MulDiv(320, (int)dpi, 96);
        limits->ptMinTrackSize.y = MulDiv(320, (int)dpi, 96);
        return 0;
    }
    case WM_CLOSE:
        close_app();
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    WNDCLASSEXW wc = {0};
    INITCOMMONCONTROLSEX common = {sizeof(common), ICC_PROGRESS_CLASS};
    RECT work, image_bounds = {0, 0, 560, 560}, input_bounds;
    MSG message;
    UINT dpi;
    int left, top, width, height, gap, result;
    (void)previous;
    (void)command_line;
    app.instance = instance;
    InitializeSRWLock(&app.image_lock);
    QueryPerformanceFrequency(&app.frequency);
    InitCommonControlsEx(&common);
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpfnWndProc = drawing_proc;
    wc.lpszClassName = drawing_class;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&wc))
        return 1;
    app.parameters = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PARAMETERS),
                                         NULL, parameters_proc, 0);
    if (app.parameters == NULL) {
        MessageBoxW(NULL, L"パラメータウィンドウを作成できませんでした。", L"起動エラー", MB_OK | MB_ICONERROR);
        return 1;
    }
    dpi = GetDpiForWindow(app.parameters);
    image_bounds.right = MulDiv(560, (int)dpi, 96);
    image_bounds.bottom = MulDiv(560, (int)dpi, 96);
    AdjustWindowRectExForDpi(&image_bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    GetWindowRect(app.parameters, &input_bounds);
    width = image_bounds.right - image_bounds.left;
    height = image_bounds.bottom - image_bounds.top;
    gap = MulDiv(18, (int)dpi, 96);
    if (height > work.bottom - work.top - gap * 2) {
        int reduction = height - (work.bottom - work.top - gap * 2);
        height -= reduction;
        width -= reduction;
    }
    left = work.left + gap;
    top = work.top + gap;
    app.drawing = CreateWindowExW(0, drawing_class, L"Mandelbrot — 描画 (512 × 512)",
                                   WS_OVERLAPPEDWINDOW, left, top, width, height,
                                   NULL, NULL, instance, NULL);
    if (app.drawing == NULL) {
        DestroyWindow(app.parameters);
        return 1;
    }
    left += width + gap;
    if (left + input_bounds.right - input_bounds.left > work.right)
        left = work.right - (input_bounds.right - input_bounds.left) - gap;
    if (left < work.left)
        left = work.left;
    SetWindowPos(app.parameters, NULL, left, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    ShowWindow(app.drawing, show);
    ShowWindow(app.parameters, SW_SHOW);
    PostMessageW(app.parameters, WM_COMMAND, IDC_RENDER, 0);
    while ((result = GetMessageW(&message, NULL, 0, 0)) > 0) {
        /* ESC works even while an edit box or the drawing window has focus. */
        if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
            stop_rendering();
            continue;
        }
        if (!IsDialogMessageW(app.parameters, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (result < 0) {
        close_app();
        return 1;
    }
    return 0;
}
