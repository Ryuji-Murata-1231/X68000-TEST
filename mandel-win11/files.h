#ifndef MANDEL_FILES_H
#define MANDEL_FILES_H
#include <windows.h>
#include "view.h"

#define MANDEL_CONFIG_CAPACITY 2048
#define MANDEL_RENDERER_ID "mandel-win11-smooth-v1"

int files_format_view(const struct mandel_view *view, char *text, size_t capacity);
int files_parse_view(const char *text, struct mandel_view *view);
HRESULT files_save_view(const wchar_t *path, const struct mandel_view *view);
/* Accepts a .mandel text file or a PNG exported by this application. */
HRESULT files_load_view(const wchar_t *path, struct mandel_view *view);
/* Pixels are top-down 0x00RRGGBB, at the exact view resolution. */
HRESULT files_save_png(const wchar_t *path, const struct mandel_view *view,
                       const uint32_t *pixels);
#endif
