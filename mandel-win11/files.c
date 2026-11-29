#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include "files.h"
#include <wincodec.h>
#include <objbase.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static const char *const palette_names[] = {"ocean", "sunset", "spectrum"};
static const wchar_t metadata_query[] = L"/tEXt/{str=MandelbrotParameters}";
#define INVALID_CONFIG HRESULT_FROM_WIN32(ERROR_INVALID_DATA)
#define TRY(call) do { hr = (call); if (FAILED(hr)) goto done; } while (0)

int files_format_view(const struct mandel_view *view, char *text, size_t capacity)
{
    int length;
    if (!view_valid(view) || text == NULL || capacity == 0) return 0;
    length = snprintf(text, capacity,
        "MandelbrotView=1\nrenderer=%s\nreal=%.17g\nimag=%.17g\nr=%.17g\n"
        "n_limit=%d\nR=%.17g\nwidth=%d\nheight=%d\npalette=%s\n",
        MANDEL_RENDERER_ID, view->params.real, view->params.imag, view->params.radius,
        view->params.limit, view->params.escape_radius, view->width, view->height,
        palette_names[view->palette]);
    return length >= 0 && (size_t)length < capacity;
}

static char *trim(char *text)
{
    char *end;
    while (isspace((unsigned char)*text)) ++text;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) --end;
    *end = '\0';
    return text;
}

int files_parse_view(const char *text, struct mandel_view *out)
{
    struct mandel_view view = {0};
    char buffer[MANDEL_CONFIG_CAPACITY], *cursor, *next, *key, *value;
    unsigned seen = 0, bit;
    int header = 0, ok, i;
    if (text == NULL || out == NULL || strlen(text) >= sizeof(buffer)) return 0;
    if (strncmp(text, "\xef\xbb\xbf", 3) == 0) text += 3;
    strcpy(buffer, text);
    cursor = buffer;
    while (*cursor) {
        next = strchr(cursor, '\n');
        if (next != NULL) *next++ = '\0';
        key = trim(cursor);
        if (*key && *key != '#' && *key != ';') {
            if (!header) {
                if (strcmp(key, "MandelbrotView=1") != 0) return 0;
                header = 1;
            } else {
                value = strchr(key, '=');
                if (value == NULL) return 0;
                *value++ = '\0'; key = trim(key); value = trim(value);
                bit = 0; ok = 0;
                if (strcmp(key, "renderer") == 0) {
                    bit = 1U << 0; ok = strcmp(value, MANDEL_RENDERER_ID) == 0;
                } else if (strcmp(key, "real") == 0) {
                    bit = 1U << 1; ok = mandel_parse_double(value, &view.params.real);
                } else if (strcmp(key, "imag") == 0) {
                    bit = 1U << 2; ok = mandel_parse_double(value, &view.params.imag);
                } else if (strcmp(key, "r") == 0) {
                    bit = 1U << 3; ok = mandel_parse_double(value, &view.params.radius);
                } else if (strcmp(key, "n_limit") == 0) {
                    bit = 1U << 4; ok = mandel_parse_limit(value, &view.params.limit);
                } else if (strcmp(key, "R") == 0) {
                    bit = 1U << 5; ok = mandel_parse_double(value, &view.params.escape_radius);
                } else if (strcmp(key, "width") == 0) {
                    bit = 1U << 6; ok = mandel_parse_limit(value, &view.width);
                } else if (strcmp(key, "height") == 0) {
                    bit = 1U << 7; ok = mandel_parse_limit(value, &view.height);
                } else if (strcmp(key, "palette") == 0) {
                    bit = 1U << 8;
                    for (i = 0; i < VIEW_PALETTES; ++i)
                        if (strcmp(value, palette_names[i]) == 0) { view.palette = i; ok = 1; }
                }
                if (!ok || (seen & bit)) return 0;
                seen |= bit;
            }
        }
        if (next == NULL) break;
        cursor = next;
    }
    if (!header || seen != 0x1ffU || !view_valid(&view)) return 0;
    *out = view; /* Never modify the caller's state on a failed load. */
    return 1;
}

static HRESULT temporary_path(const wchar_t *target, wchar_t **out)
{
    static volatile LONG serial;
    size_t capacity;
    wchar_t *path;
    HANDLE file;
    DWORD error = ERROR_FILE_EXISTS;
    int attempt;
    if (target == NULL || *target == L'\0') return E_INVALIDARG;
    capacity = wcslen(target) + 80;
    if (capacity > 32767) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
    path = malloc(capacity * sizeof(*path));
    if (path == NULL) return E_OUTOFMEMORY;
    for (attempt = 0; attempt < 16; ++attempt) {
        swprintf(path, capacity, L"%ls.tmp-%lu-%llu-%ld", target,
                 GetCurrentProcessId(), (unsigned long long)GetTickCount64(), InterlockedIncrement(&serial));
        file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file); *out = path; return S_OK;
        }
        error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) break;
    }
    free(path);
    return HRESULT_FROM_WIN32(error);
}

static HRESULT finish_file(wchar_t *temporary, const wchar_t *target, HRESULT hr)
{
    if (SUCCEEDED(hr) && !MoveFileExW(temporary, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        hr = HRESULT_FROM_WIN32(GetLastError());
    if (FAILED(hr)) DeleteFileW(temporary);
    free(temporary);
    return hr;
}

HRESULT files_save_view(const wchar_t *path, const struct mandel_view *view)
{
    char text[MANDEL_CONFIG_CAPACITY];
    wchar_t *temporary = NULL;
    HANDLE file;
    DWORD written = 0, length;
    HRESULT hr;
    if (!files_format_view(view, text, sizeof(text))) return E_INVALIDARG;
    hr = temporary_path(path, &temporary);
    if (FAILED(hr)) return hr;
    length = (DWORD)strlen(text);
    file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) hr = HRESULT_FROM_WIN32(GetLastError());
    else {
        if (!WriteFile(file, text, length, &written, NULL) || written != length)
            hr = HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
        else if (!FlushFileBuffers(file)) hr = HRESULT_FROM_WIN32(GetLastError());
        CloseHandle(file);
    }
    return finish_file(temporary, path, hr);
}

static HRESULT create_factory(IWICImagingFactory **factory, int *uninitialize)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    *uninitialize = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return hr;
    return CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                             &IID_IWICImagingFactory, (void **)factory);
}

HRESULT files_save_png(const wchar_t *path, const struct mandel_view *view, const uint32_t *pixels)
{
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapEncoder *encoder = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IWICMetadataQueryWriter *metadata = NULL;
    IWICBitmap *bitmap = NULL;
    IWICFormatConverter *converter = NULL;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    PROPVARIANT value = {0};
    char text[MANDEL_CONFIG_CAPACITY];
    wchar_t *temporary = NULL;
    int uninitialize = 0;
    HRESULT hr;
    if (pixels == NULL || !files_format_view(view, text, sizeof(text))) return E_INVALIDARG;
    hr = temporary_path(path, &temporary);
    if (FAILED(hr)) return hr;
    TRY(create_factory(&factory, &uninitialize));
    TRY(IWICImagingFactory_CreateStream(factory, &stream));
    TRY(IWICStream_InitializeFromFilename(stream, temporary, GENERIC_WRITE));
    TRY(IWICImagingFactory_CreateEncoder(factory, &GUID_ContainerFormatPng, NULL, &encoder));
    TRY(IWICBitmapEncoder_Initialize(encoder, (IStream *)stream, WICBitmapEncoderNoCache));
    TRY(IWICBitmapEncoder_CreateNewFrame(encoder, &frame, NULL));
    TRY(IWICBitmapFrameEncode_Initialize(frame, NULL));
    TRY(IWICBitmapFrameEncode_SetSize(frame, (UINT)view->width, (UINT)view->height));
    TRY(IWICBitmapFrameEncode_SetPixelFormat(frame, &format));
    if (!IsEqualGUID(&format, &GUID_WICPixelFormat24bppBGR)) { hr = E_FAIL; goto done; }
    TRY(IWICBitmapFrameEncode_GetMetadataQueryWriter(frame, &metadata));
    value.vt = VT_LPSTR; value.pszVal = text; /* borrowed ASCII string, not PROPVARIANT-owned */
    TRY(IWICMetadataQueryWriter_SetMetadataByName(metadata, metadata_query, &value));
    TRY(IWICImagingFactory_CreateBitmapFromMemory(factory, (UINT)view->width, (UINT)view->height,
          &GUID_WICPixelFormat32bppBGR, (UINT)view->width * 4U,
          (UINT)((size_t)view->width * view->height * 4U), (BYTE *)pixels, &bitmap));
    TRY(IWICImagingFactory_CreateFormatConverter(factory, &converter));
    TRY(IWICFormatConverter_Initialize(converter, (IWICBitmapSource *)bitmap,
          &GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom));
    TRY(IWICBitmapFrameEncode_WriteSource(frame, (IWICBitmapSource *)converter, NULL));
    TRY(IWICBitmapFrameEncode_Commit(frame));
    TRY(IWICBitmapEncoder_Commit(encoder));
done:
    if (converter) IWICFormatConverter_Release(converter);
    if (bitmap) IWICBitmap_Release(bitmap);
    if (metadata) IWICMetadataQueryWriter_Release(metadata);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (encoder) IWICBitmapEncoder_Release(encoder);
    if (stream) IWICStream_Release(stream);
    if (factory) IWICImagingFactory_Release(factory);
    if (uninitialize) CoUninitialize();
    return finish_file(temporary, path, hr);
}

static HRESULT load_png_view(const wchar_t *path, struct mandel_view *out)
{
    IWICImagingFactory *factory = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICMetadataQueryReader *metadata = NULL;
    PROPVARIANT value = {0};
    struct mandel_view view;
    UINT width, height;
    int uninitialize = 0;
    HRESULT hr;
    TRY(create_factory(&factory, &uninitialize));
    TRY(IWICImagingFactory_CreateDecoderFromFilename(factory, path, NULL, GENERIC_READ,
          WICDecodeMetadataCacheOnDemand, &decoder));
    TRY(IWICBitmapDecoder_GetFrame(decoder, 0, &frame));
    TRY(IWICBitmapFrameDecode_GetMetadataQueryReader(frame, &metadata));
    TRY(IWICMetadataQueryReader_GetMetadataByName(metadata, metadata_query, &value));
    if (value.vt != VT_LPSTR || value.pszVal == NULL || !files_parse_view(value.pszVal, &view)) {
        hr = INVALID_CONFIG; goto done;
    }
    TRY(IWICBitmapFrameDecode_GetSize(frame, &width, &height));
    if (width != (UINT)view.width || height != (UINT)view.height) { hr = INVALID_CONFIG; goto done; }
    *out = view;
done:
    PropVariantClear(&value);
    if (metadata) IWICMetadataQueryReader_Release(metadata);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (factory) IWICImagingFactory_Release(factory);
    if (uninitialize) CoUninitialize();
    return hr;
}

HRESULT files_load_view(const wchar_t *path, struct mandel_view *view)
{
    static const unsigned char png_signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    char text[MANDEL_CONFIG_CAPACITY];
    FILE *file = _wfopen(path, L"rb");
    size_t length;
    int bad;
    if (file == NULL) return HRESULT_FROM_WIN32(ERROR_OPEN_FAILED);
    length = fread(text, 1, sizeof(png_signature), file);
    if (length == sizeof(png_signature) && memcmp(text, png_signature, sizeof(png_signature)) == 0) {
        fclose(file); return load_png_view(path, view);
    }
    rewind(file);
    length = fread(text, 1, sizeof(text) - 1, file);
    bad = ferror(file) || fgetc(file) != EOF || memchr(text, '\0', length) != NULL;
    fclose(file);
    if (bad) return INVALID_CONFIG;
    text[length] = '\0';
    return files_parse_view(text, view) ? S_OK : INVALID_CONFIG;
}
