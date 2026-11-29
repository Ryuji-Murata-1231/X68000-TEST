#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <process.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "view.h"
#include "files.h"
#include "resource.h"

#define WM_RENDER_PROGRESS (WM_APP + 1)
#define WM_RENDER_DONE (WM_APP + 2)
#define RESIZE_TIMER 1
#define MAX_WORKERS 16

struct render_frame {
    struct mandel_view view; /* immutable until every worker has stopped */
    uint32_t *pixels;
    double *axis;
    unsigned generation;
    volatile LONG cancel, next_row, completed, error, workers;
    LARGE_INTEGER started;
};

static struct {
    HINSTANCE instance;
    HWND parameters, drawing;
    HANDLE thread;
    int ready, closing, pending, sizing;
    unsigned generation;
    SRWLOCK image_lock;
    struct render_frame *frame;
    struct mandel_view desired;
    LARGE_INTEGER frequency;
} app;
static const wchar_t drawing_class[] = L"MandelbrotWin11Drawing";
static void begin_rendering(void);
static void update_save_controls(void);

static LONG atomic_read(volatile LONG *value)
{
    return InterlockedCompareExchange(value, 0, 0);
}

/* app.frame stays alive and unchanged until the coordinator has exited. */
static int is_cancelled(void)
{
    return atomic_read(&app.frame->cancel) != 0;
}

static void status_text(const wchar_t *text)
{
    SetDlgItemTextW(app.parameters, IDC_STATUS, text);
}

static unsigned __stdcall render_rows(void *argument)
{
    struct render_frame *frame = argument;
    const struct mandel_view *view = &frame->view;
    uint32_t *row = malloc((size_t)view->width * sizeof(*row));
    double imag, ignored, magnitude;
    int x, y, iteration;
    LONG completed;
    if (row == NULL) {
        InterlockedExchange(&frame->error, 1);
        InterlockedExchange(&frame->cancel, 1);
        return 0;
    }
    while (!is_cancelled()) {
        y = (int)InterlockedIncrement(&frame->next_row);
        if (y >= view->height) break;
        view_coordinate(view, 0, y + 0.5, &ignored, &imag);
        for (x = 0; x < view->width; ++x) {
            if ((x & 15) == 0 && is_cancelled()) break;
            iteration = mandel_escape_sample(frame->axis[x], imag, view->params.limit,
                        view->params.escape_radius, is_cancelled, &magnitude);
            if (iteration < 0) break;
            row[x] = view_color(view_smooth_iteration(iteration, magnitude), view->palette);
        }
        if (x != view->width || is_cancelled()) break;
        AcquireSRWLockExclusive(&app.image_lock);
        memcpy(frame->pixels + (size_t)y * view->width, row,
                (size_t)view->width * sizeof(*row));
        ReleaseSRWLockExclusive(&app.image_lock);
        completed = InterlockedIncrement(&frame->completed);
        if ((completed & 7) == 0 || completed == view->height)
            PostMessageW(app.parameters, WM_RENDER_PROGRESS, frame->generation, 0);
    }
    free(row);
    return 0;
}

static unsigned __stdcall render_coordinator(void *argument)
{
    struct render_frame *frame = argument;
    HANDLE workers[MAX_WORKERS - 1];
    SYSTEM_INFO system;
    unsigned requested, created = 0, i;
    GetSystemInfo(&system);
    requested = system.dwNumberOfProcessors > 1 ? system.dwNumberOfProcessors - 1 : 1;
    if (requested > MAX_WORKERS) requested = MAX_WORKERS;
    for (i = 1; i < requested && !is_cancelled(); ++i) {
        HANDLE worker = (HANDLE)_beginthreadex(NULL, 0, render_rows, frame, 0, NULL);
        if (worker == NULL) break;
        SetThreadPriority(worker, THREAD_PRIORITY_BELOW_NORMAL);
        workers[created++] = worker;
    }
    InterlockedExchange(&frame->workers, (LONG)created + 1);
    render_rows(frame);
    for (i = 0; i < created; ++i) {
        WaitForSingleObject(workers[i], INFINITE);
        CloseHandle(workers[i]);
    }
    /* No worker sends synchronous UI messages: closing may wait for this thread. */
    PostMessageW(app.parameters, WM_RENDER_DONE, frame->generation, 0);
    return 0;
}

static void free_frame(struct render_frame *frame)
{
    if (frame == NULL) return;
    free(frame->pixels); free(frame->axis); free(frame);
}

static void stop_rendering(void)
{
    KillTimer(app.drawing, RESIZE_TIMER);
    app.pending = 0;
    if (app.thread != NULL) {
        InterlockedExchange(&app.frame->cancel, 1);
        EnableWindow(GetDlgItem(app.parameters, IDC_STOP), FALSE);
        status_text(L"中断しています…");
    }
}

static void close_app(void)
{
    if (app.closing) return;
    app.closing = 1; app.ready = 0;
    KillTimer(app.drawing, RESIZE_TIMER);
    if (app.thread != NULL) {
        InterlockedExchange(&app.frame->cancel, 1);
        WaitForSingleObject(app.thread, INFINITE);
        CloseHandle(app.thread); app.thread = NULL;
    }
    free_frame(app.frame); app.frame = NULL;
    if (app.drawing != NULL) DestroyWindow(app.drawing);
    if (app.parameters != NULL) DestroyWindow(app.parameters);
    PostQuitMessage(0);
}

static void set_number(int control, double value)
{
    wchar_t text[80];
    /* Keep simple values readable without losing round-trip precision. */
    swprintf(text, 80, L"%.15g", value);
    if (wcstod(text, NULL) != value) swprintf(text, 80, L"%.17g", value);
    SetDlgItemTextW(app.parameters, control, text);
}

static void set_navigation_fields(const struct mandel_params *p)
{
    set_number(IDC_CREAL, p->real); set_number(IDC_CIMAG, p->imag); set_number(IDC_RADIUS, p->radius);
}

static void set_fields(const struct mandel_params *p)
{
    set_navigation_fields(p);
    set_number(IDC_ESCAPE, p->escape_radius);
    SetDlgItemInt(app.parameters, IDC_LIMIT, (UINT)p->limit, FALSE);
}

static int client_size(int *width, int *height)
{
    RECT rect;
    if (app.drawing == NULL || IsIconic(app.drawing)) return 0;
    GetClientRect(app.drawing, &rect);
    *width = (int)rect.right; *height = (int)rect.bottom;
    return view_size_valid(*width, *height);
}

static void sync_size_fields(void)
{
    RECT rect;
    if (app.parameters == NULL || app.drawing == NULL || IsIconic(app.drawing)) return;
    GetClientRect(app.drawing, &rect);
    SetDlgItemInt(app.parameters, IDC_WIDTH, (UINT)rect.right, FALSE);
    SetDlgItemInt(app.parameters, IDC_HEIGHT, (UINT)rect.bottom, FALSE);
}

static int get_ascii(int control, char text[640])
{
    wchar_t wide[160];
    GetDlgItemTextW(app.parameters, control, wide, 160);
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, text, 640, NULL, NULL) > 0;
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
    if (!get_ascii(control, text) || !mandel_parse_double(text, value)) return input_error(control, message);
    return 1;
}

static int get_parameters(struct mandel_params *p)
{
    char text[640];
    if (!get_number(IDC_CREAL, &p->real, L"C(real) に有限の数値を入力してください。") ||
        !get_number(IDC_CIMAG, &p->imag, L"C(imag) に有限の数値を入力してください。") ||
        !get_number(IDC_RADIUS, &p->radius, L"r に0以外の数値を入力してください。")) return 0;
    p->radius = fabs(p->radius);
    if (p->radius == 0) return input_error(IDC_RADIUS, L"r は0にできません。縦方向の半幅を指定してください。");
    if (!get_ascii(IDC_LIMIT, text) || !mandel_parse_limit(text, &p->limit))
        return input_error(IDC_LIMIT, L"n limit は1～2147483647の整数で指定してください。");
    if (!get_number(IDC_ESCAPE, &p->escape_radius, L"R に正の数値を入力してください。")) return 0;
    if (p->escape_radius <= 0 || !isfinite(p->escape_radius * p->escape_radius) ||
        p->escape_radius * p->escape_radius == 0)
        return input_error(IDC_ESCAPE, L"R は正の数で、Rの2乗が倍精度で表せる範囲にしてください。");
    return 1;
}

static int palette_selection(void)
{
    int selection = (int)SendDlgItemMessageW(app.parameters, IDC_PALETTE, CB_GETCURSEL, 0, 0);
    return selection >= 0 && selection < VIEW_PALETTES ? selection : 0;
}

static void update_save_controls(void)
{
    int complete = app.frame != NULL && app.thread == NULL && !app.pending &&
        atomic_read(&app.frame->completed) == app.frame->view.height && !atomic_read(&app.frame->error);
    EnableWindow(GetDlgItem(app.parameters, IDC_SAVE_PNG), complete);
}

static void request_view(const struct mandel_view *view)
{
    if (app.closing || !view_valid(view)) return;
    app.desired = *view; app.pending = 1;
    if (app.thread != NULL) {
        InterlockedExchange(&app.frame->cancel, 1);
        status_text(L"新しい表示へ切り替えています…");
    } else begin_rendering();
    update_save_controls();
}

static void begin_rendering(void)
{
    struct render_frame *frame = calloc(1, sizeof(*frame));
    wchar_t description[240], title[100];
    double ignored;
    size_t count, i;
    app.pending = 0;
    EnableWindow(GetDlgItem(app.parameters, IDC_SAVE_PNG), FALSE);
    if (frame == NULL) goto memory_error;
    frame->view = app.desired;
    count = (size_t)frame->view.width * frame->view.height;
    frame->pixels = malloc(count * sizeof(*frame->pixels));
    frame->axis = malloc((size_t)frame->view.width * sizeof(*frame->axis));
    if (frame->pixels == NULL || frame->axis == NULL) { free_frame(frame); goto memory_error; }
    frame->generation = ++app.generation; frame->next_row = -1;
    for (i = 0; i < count; ++i) frame->pixels[i] = 0x00151b25U;
    for (i = 0; i < (size_t)frame->view.width; ++i)
        view_coordinate(&frame->view, (double)i + 0.5, 0, &frame->axis[i], &ignored);
    free_frame(app.frame); /* previous coordinator has already exited */
    app.frame = frame;
    SendDlgItemMessageW(app.parameters, IDC_PROGRESS, PBM_SETRANGE32, 0, frame->view.height);
    SendDlgItemMessageW(app.parameters, IDC_PROGRESS, PBM_SETPOS, 0, 0);
    swprintf(description, 240, L"中心: %.12g, %.12g\nr: %.12g / 表示比率 %.4g : 1",
             frame->view.params.real, frame->view.params.imag, frame->view.params.radius,
             (double)frame->view.width / frame->view.height);
    SetDlgItemTextW(app.parameters, IDC_VIEW_INFO, description);
    swprintf(title, 100, L"Mandelbrot — 描画 (%d × %d)", frame->view.width, frame->view.height);
    SetWindowTextW(app.drawing, title);
    status_text(L"描画中 0% — ESCで中断");
    InvalidateRect(app.drawing, NULL, FALSE);
    QueryPerformanceCounter(&frame->started);
    app.thread = (HANDLE)_beginthreadex(NULL, 0, render_coordinator, frame, 0, NULL);
    if (app.thread != NULL) {
        SetThreadPriority(app.thread, THREAD_PRIORITY_BELOW_NORMAL);
        EnableWindow(GetDlgItem(app.parameters, IDC_STOP), TRUE);
    } else {
        status_text(L"計算用スレッドを作成できませんでした。");
        EnableWindow(GetDlgItem(app.parameters, IDC_STOP), FALSE);
    }
    update_save_controls();
    return;
memory_error:
    status_text(L"画像を確保できません。描画サイズを小さくしてください。");
    EnableWindow(GetDlgItem(app.parameters, IDC_STOP), FALSE);
    update_save_controls();
}

static void start_rendering(void)
{
    struct mandel_view next = app.desired;
    KillTimer(app.drawing, RESIZE_TIMER);
    if (!get_parameters(&next.params)) return;
    if (!client_size(&next.width, &next.height)) {
        status_text(L"描画サイズは各160～8192、合計32メガ画素以内にしてください。"); return;
    }
    next.palette = palette_selection();
    if (!view_valid(&next)) {
        input_error(IDC_RADIUS, L"表示範囲が倍精度で表せません。中心を調整するか、rを大きくしてください。"); return;
    }
    request_view(&next);
}

static void request_resize(void)
{
    struct mandel_view next = app.desired;
    KillTimer(app.drawing, RESIZE_TIMER);
    if (!app.ready || app.closing) return;
    sync_size_fields();
    if (!client_size(&next.width, &next.height) || !view_valid(&next)) {
        status_text(L"このサイズでは描画できません。サイズか拡大率を調整してください。"); return;
    }
    if (next.width != app.desired.width || next.height != app.desired.height) request_view(&next);
}

static void apply_size(void)
{
    struct mandel_view next = app.desired;
    char text[640];
    RECT bounds;
    if (!get_ascii(IDC_WIDTH, text) || !mandel_parse_limit(text, &next.width) ||
        !get_ascii(IDC_HEIGHT, text) || !mandel_parse_limit(text, &next.height) ||
        !view_size_valid(next.width, next.height)) {
        input_error(IDC_WIDTH, L"幅・高さは各160～8192の整数、合計32メガ画素以内で指定してください。"); return;
    }
    if (!get_parameters(&next.params)) return;
    next.palette = palette_selection();
    if (!view_valid(&next)) {
        input_error(IDC_RADIUS, L"この描画サイズでは座標を区別できません。rを大きくしてください。"); return;
    }
    if (IsZoomed(app.drawing) || IsIconic(app.drawing)) ShowWindow(app.drawing, SW_RESTORE);
    bounds.left = bounds.top = 0; bounds.right = next.width; bounds.bottom = next.height;
    AdjustWindowRectExForDpi(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.drawing));
    SetWindowPos(app.drawing, NULL, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    KillTimer(app.drawing, RESIZE_TIMER);
    sync_size_fields();
    if (client_size(&next.width, &next.height) && view_valid(&next)) request_view(&next);
}

static void file_error(int writing)
{
    MessageBoxW(app.parameters, writing ?
        L"保存できませんでした。保存先の空き容量と書き込み権限を確認してください。" :
        L"描画設定を読み込めませんでした。\n本アプリで保存した設定ファイル、または設定を含むPNGを選んでください。\n対応していない形式・描画バージョンや、範囲外の値は読み込めません。",
        writing ? L"保存エラー" : L"読み込みエラー", MB_OK | MB_ICONERROR);
}

static int choose_file(int saving, int png, wchar_t path[32768])
{
    static const wchar_t png_filter[] = L"PNG画像 (*.png)\0*.png\0\0";
    static const wchar_t config_filter[] = L"Mandelbrot設定 (*.mandel)\0*.mandel\0\0";
    static const wchar_t open_filter[] =
        L"Mandelbrot設定・PNG (*.mandel;*.png)\0*.mandel;*.png\0すべてのファイル\0*.*\0\0";
    OPENFILENAMEW dialog = {0};
    SYSTEMTIME now;
    int selected;
    path[0] = L'\0';
    if (saving) {
        GetLocalTime(&now);
        swprintf(path, 32768, L"mandelbrot-%04u%02u%02u-%02u%02u%02u.%ls",
                 now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
                 png ? L"png" : L"mandel");
    }
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = app.parameters;
    dialog.lpstrFile = path;
    dialog.nMaxFile = 32768;
    dialog.lpstrFilter = saving ? (png ? png_filter : config_filter) : open_filter;
    dialog.lpstrDefExt = saving ? (png ? L"png" : L"mandel") : NULL;
    dialog.lpstrTitle = saving ? (png ? L"描画画像をPNGで保存" : L"現在の描画設定を保存") : L"設定ファイルまたはPNGから描画条件を読み込む";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                   (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    selected = saving ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
    if (!selected && CommDlgExtendedError() != 0)
        MessageBoxW(app.parameters, L"ファイル選択ダイアログを開けませんでした。", L"ファイル操作エラー", MB_OK | MB_ICONERROR);
    return selected;
}

static void save_png_image(void)
{
    wchar_t *path;
    struct mandel_view view;
    uint32_t *pixels;
    size_t bytes;
    HRESULT hr;
    HCURSOR cursor;
    if (app.thread != NULL || app.pending || app.frame == NULL ||
        atomic_read(&app.frame->completed) != app.frame->view.height || atomic_read(&app.frame->error)) {
        status_text(L"PNG保存は描画が完了してから利用できます。"); return;
    }
    view = app.frame->view;
    bytes = (size_t)view.width * view.height * sizeof(*pixels);
    path = malloc(32768 * sizeof(*path)); pixels = malloc(bytes);
    if (path == NULL || pixels == NULL) {
        free(path); free(pixels);
        MessageBoxW(app.parameters, L"保存用メモリを確保できませんでした。", L"保存エラー", MB_OK | MB_ICONERROR);
        return;
    }
    /* The common dialog pumps messages. Snapshot first, so later navigation
       cannot change the exported pixels or invalidate their original frame. */
    AcquireSRWLockShared(&app.image_lock);
    memcpy(pixels, app.frame->pixels, bytes);
    ReleaseSRWLockShared(&app.image_lock);
    if (choose_file(1, 1, path)) {
        status_text(L"PNGを保存しています…"); UpdateWindow(app.parameters);
        cursor = SetCursor(LoadCursorW(NULL, IDC_WAIT));
        hr = files_save_png(path, &view, pixels);
        SetCursor(cursor);
        if (FAILED(hr)) { status_text(L"PNGの保存に失敗しました。"); file_error(1); }
        else status_text(L"PNGを保存しました。描画設定も画像内に記録しています。");
    }
    free(path); free(pixels);
}

static void save_view_file(void)
{
    struct mandel_view view = app.frame != NULL ? app.frame->view : app.desired;
    wchar_t *path = malloc(32768 * sizeof(*path));
    if (path == NULL) { file_error(1); return; }
    if (choose_file(1, 0, path)) {
        if (FAILED(files_save_view(path, &view))) file_error(1);
        else status_text(L"現在の描画設定を保存しました。");
    }
    free(path);
}

static void load_view_path(const wchar_t *path)
{
    struct mandel_view loaded;
    RECT bounds;
    int width, height;
    if (FAILED(files_load_view(path, &loaded))) { file_error(0); return; }
    /* Restore the saved client pixel dimensions too, even on another DPI. */
    if (IsZoomed(app.drawing) || IsIconic(app.drawing)) ShowWindow(app.drawing, SW_RESTORE);
    bounds.left = bounds.top = 0; bounds.right = loaded.width; bounds.bottom = loaded.height;
    AdjustWindowRectExForDpi(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.drawing));
    if (!SetWindowPos(app.drawing, NULL, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)) { file_error(0); return; }
    KillTimer(app.drawing, RESIZE_TIMER);
    sync_size_fields();
    if (!client_size(&width, &height) || width != loaded.width || height != loaded.height) {
        MessageBoxW(app.parameters, L"保存された描画サイズへ変更できませんでした。", L"読み込みエラー", MB_OK | MB_ICONERROR);
        return;
    }
    set_fields(&loaded.params);
    SendDlgItemMessageW(app.parameters, IDC_PALETTE, CB_SETCURSEL, loaded.palette, 0);
    request_view(&loaded);
}

static void load_view_file(void)
{
    wchar_t *path = malloc(32768 * sizeof(*path));
    if (path == NULL) { file_error(0); return; }
    if (choose_file(0, 0, path)) load_view_path(path);
    free(path);
}

static void drop_view_file(HDROP drop)
{
    wchar_t *path = NULL;
    UINT length = 0, copied = 0;
    UINT count = DragQueryFileW(drop, 0xffffffffU, NULL, 0);
    if (count == 1) {
        length = DragQueryFileW(drop, 0, NULL, 0);
        if (length > 0 && length < 32767) {
            path = malloc(((size_t)length + 1) * sizeof(*path));
            if (path != NULL) copied = DragQueryFileW(drop, 0, path, length + 1);
        }
    }
    /* Release the Shell-owned handle before loading or showing any modal UI. */
    DragFinish(drop);
    if (!app.ready || app.closing || !IsWindowEnabled(app.parameters)) { free(path); return; }
    if (count != 1) {
        MessageBoxW(app.parameters, L"PNGまたは設定ファイルを1つずつドロップしてください。",
                    L"ファイルの読み込み", MB_OK | MB_ICONINFORMATION);
    } else if (path == NULL || copied == 0 || copied != length) file_error(0);
    else load_view_path(path);
    free(path);
}

static void navigate_at(int x, int y, double factor, int recenter)
{
    struct mandel_view next = app.desired;
    KillTimer(app.drawing, RESIZE_TIMER);
    if (!app.ready || !client_size(&next.width, &next.height) ||
        x < 0 || x >= next.width || y < 0 || y >= next.height) return;
    if (!(recenter ? view_recenter(&next, x + 0.5, y + 0.5) :
                    view_zoom(&next, x + 0.5, y + 0.5, factor))) {
        status_text(L"倍精度の拡大限界に達しました。これ以上は拡大できません。"); return;
    }
    set_navigation_fields(&next.params);
    request_view(&next);
}

static void render_done(unsigned generation)
{
    wchar_t text[180];
    LARGE_INTEGER finished;
    struct render_frame *frame = app.frame;
    LONG completed;
    double elapsed;
    if (app.closing || frame == NULL || generation != frame->generation || app.thread == NULL) return;
    WaitForSingleObject(app.thread, INFINITE);
    CloseHandle(app.thread); app.thread = NULL;
    if (app.pending) { begin_rendering(); return; }
    EnableWindow(GetDlgItem(app.parameters, IDC_STOP), FALSE);
    QueryPerformanceCounter(&finished);
    elapsed = (double)(finished.QuadPart - frame->started.QuadPart) / app.frequency.QuadPart;
    completed = atomic_read(&frame->completed);
    if (atomic_read(&frame->error)) status_text(L"計算用メモリが不足しました。描画サイズを小さくしてください。");
    else {
        swprintf(text, 180, L"%ls — %d × %d / %ldスレッド\n%ld / %d 行、%.3f 秒",
                 completed == frame->view.height ? L"描画完了" : L"中断しました",
                 frame->view.width, frame->view.height, atomic_read(&frame->workers),
                 completed, frame->view.height, elapsed);
        status_text(text);
    }
    SendDlgItemMessageW(app.parameters, IDC_PROGRESS, PBM_SETPOS, completed, 0);
    InvalidateRect(app.drawing, NULL, FALSE);
    update_save_controls();
}

static INT_PTR CALLBACK parameters_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (message) {
    case WM_INITDIALOG: {
        int control;
        app.parameters = window;
        for (control = IDC_CREAL; control <= IDC_HEIGHT; ++control)
            SendDlgItemMessageW(window, control, EM_SETLIMITTEXT, 150, 0);
        set_fields(&app.desired.params);
        SetDlgItemInt(window, IDC_WIDTH, (UINT)app.desired.width, FALSE);
        SetDlgItemInt(window, IDC_HEIGHT, (UINT)app.desired.height, FALSE);
        SendDlgItemMessageW(window, IDC_PALETTE, CB_ADDSTRING, 0, (LPARAM)L"オーシャン");
        SendDlgItemMessageW(window, IDC_PALETTE, CB_ADDSTRING, 0, (LPARAM)L"サンセット");
        SendDlgItemMessageW(window, IDC_PALETTE, CB_ADDSTRING, 0, (LPARAM)L"スペクトル");
        SendDlgItemMessageW(window, IDC_PALETTE, CB_SETCURSEL, 0, 0);
        EnableWindow(GetDlgItem(window, IDC_STOP), FALSE);
        EnableWindow(GetDlgItem(window, IDC_SAVE_PNG), FALSE);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDOK: case IDC_RENDER: start_rendering(); return TRUE;
        case IDCANCEL: case IDC_STOP: stop_rendering(); return TRUE;
        case IDC_APPLY_SIZE: apply_size(); return TRUE;
        case IDC_SAVE_PNG: save_png_image(); return TRUE;
        case IDC_SAVE_VIEW: save_view_file(); return TRUE;
        case IDC_LOAD_VIEW: load_view_file(); return TRUE;
        case IDC_PALETTE:
            if (HIWORD(wp) == CBN_SELCHANGE) start_rendering();
            return TRUE;
        case IDC_DEFAULTS: case IDC_OVERVIEW: {
            struct mandel_params defaults;
            mandel_defaults(&defaults);
            if (LOWORD(wp) == IDC_OVERVIEW) { defaults.real = -0.5; defaults.radius = 1.1; }
            set_fields(&defaults); start_rendering(); return TRUE;
        }
        }
        break;
    case WM_RENDER_PROGRESS:
        if (!app.closing && app.frame != NULL && (unsigned)wp == app.frame->generation && !app.pending) {
            LONG completed = atomic_read(&app.frame->completed);
            wchar_t text[120];
            if (!is_cancelled()) {
                swprintf(text, 120, L"描画中 %ld%% — %d × %d\nESCで中断 / マウス操作で表示変更",
                         completed * 100 / app.frame->view.height, app.frame->view.width, app.frame->view.height);
                status_text(text);
            }
            SendDlgItemMessageW(window, IDC_PROGRESS, PBM_SETPOS, completed, 0);
            InvalidateRect(app.drawing, NULL, FALSE);
        }
        return TRUE;
    case WM_RENDER_DONE: render_done((unsigned)wp); return TRUE;
    case WM_CLOSE: close_app(); return TRUE;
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
        GetClientRect(window, &rect);
        if (app.frame != NULL) {
            bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bitmap.bmiHeader.biWidth = app.frame->view.width;
            bitmap.bmiHeader.biHeight = -app.frame->view.height;
            bitmap.bmiHeader.biPlanes = 1; bitmap.bmiHeader.biBitCount = 32;
            bitmap.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, COLORONCOLOR);
            AcquireSRWLockShared(&app.image_lock);
            StretchDIBits(dc, 0, 0, (int)rect.right, (int)rect.bottom, 0, 0,
                          app.frame->view.width, app.frame->view.height,
                          app.frame->pixels, &bitmap, DIB_RGB_COLORS, SRCCOPY);
            ReleaseSRWLockShared(&app.image_lock);
        } else FillRect(dc, &rect, (HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(window, &paint); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_DROPFILES: drop_view_file((HDROP)wp); return 0;
    case WM_ENTERSIZEMOVE: app.sizing = 1; return 0;
    case WM_EXITSIZEMOVE: app.sizing = 0; request_resize(); return 0;
    case WM_SIZE:
        InvalidateRect(window, NULL, FALSE);
        if (app.ready && wp != SIZE_MINIMIZED) {
            sync_size_fields();
            if (!app.sizing) SetTimer(window, RESIZE_TIMER, 180, NULL);
        }
        return 0;
    case WM_TIMER:
        if (wp == RESIZE_TIMER) { request_resize(); return 0; }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(window); navigate_at(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 1, 1); return 0;
    case WM_MOUSEWHEEL: {
        POINT point = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(window, &point);
        navigate_at(point.x, point.y, pow(0.8, (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA), 0);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { stop_rendering(); return 0; }
        break;
    case WM_DPICHANGED: {
        const RECT *rect = (const RECT *)lp;
        SetWindowPos(window, NULL, rect->left, rect->top, rect->right - rect->left,
                     rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *limits = (MINMAXINFO *)lp;
        RECT bounds = {0, 0, VIEW_MIN_SIZE, VIEW_MIN_SIZE};
        UINT dpi = GetDpiForWindow(window);
        if (dpi == 0) dpi = 96;
        AdjustWindowRectExForDpi(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        limits->ptMinTrackSize.x = bounds.right - bounds.left;
        limits->ptMinTrackSize.y = bounds.bottom - bounds.top;
        return 0;
    }
    case WM_CLOSE: close_app(); return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    WNDCLASSEXW wc = {0};
    INITCOMMONCONTROLSEX common = {sizeof(common), ICC_PROGRESS_CLASS};
    RECT work, bounds = {0, 0, 960, 540}, input_bounds;
    MSG message;
    UINT dpi;
    int left, top, width, height, gap, result;
    (void)previous; (void)command_line;
    app.instance = instance;
    mandel_defaults(&app.desired.params);
    app.desired.width = 960; app.desired.height = 540;
    InitializeSRWLock(&app.image_lock);
    QueryPerformanceFrequency(&app.frequency);
    InitCommonControlsEx(&common);
    wc.cbSize = sizeof(wc); wc.hInstance = instance;
    wc.lpfnWndProc = drawing_proc; wc.lpszClassName = drawing_class;
    wc.hCursor = LoadCursorW(NULL, IDC_CROSS); wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&wc)) return 1;
    app.parameters = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PARAMETERS), NULL, parameters_proc, 0);
    if (app.parameters == NULL) return 1;
    dpi = GetDpiForWindow(app.parameters);
    AdjustWindowRectExForDpi(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    GetWindowRect(app.parameters, &input_bounds);
    width = bounds.right - bounds.left; height = bounds.bottom - bounds.top;
    gap = MulDiv(18, (int)dpi, 96);
    if (height > work.bottom - work.top - gap * 2) height = work.bottom - work.top - gap * 2;
    left = work.left + gap; top = work.top + gap;
    app.drawing = CreateWindowExW(0, drawing_class, L"Mandelbrot — 描画", WS_OVERLAPPEDWINDOW,
                                   left, top, width, height, NULL, NULL, instance, NULL);
    if (app.drawing == NULL) { DestroyWindow(app.parameters); return 1; }
    DragAcceptFiles(app.drawing, TRUE);
    left += width + gap;
    if (left + input_bounds.right - input_bounds.left > work.right)
        left = work.right - (input_bounds.right - input_bounds.left) - gap;
    if (left < work.left) left = work.left;
    SetWindowPos(app.parameters, NULL, left, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    ShowWindow(app.drawing, show); ShowWindow(app.parameters, SW_SHOW);
    app.ready = 1; sync_size_fields();
    PostMessageW(app.parameters, WM_COMMAND, IDC_RENDER, 0);
    while ((result = GetMessageW(&message, NULL, 0, 0)) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) { stop_rendering(); continue; }
        if (!IsDialogMessageW(app.parameters, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    if (result < 0) { close_app(); return 1; }
    return 0;
}
