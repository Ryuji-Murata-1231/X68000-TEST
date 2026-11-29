#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include "files.h"
#include <wincodec.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++failures; } } while (0)
#define TRY(c) do { hr = (c); if (FAILED(hr)) goto done; } while (0)

static int equal_view(const struct mandel_view *a, const struct mandel_view *b)
{
    return a->width == b->width && a->height == b->height && a->palette == b->palette &&
        a->params.real == b->params.real && a->params.imag == b->params.imag &&
        a->params.radius == b->params.radius && a->params.limit == b->params.limit &&
        a->params.escape_radius == b->params.escape_radius;
}

/* Independent WIC decode verifies the written PNG's actual RGB pixels. */
static HRESULT read_png(const wchar_t *path, uint32_t **pixels, UINT *width, UINT *height)
{
    IWICImagingFactory *factory = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    uint32_t *result = NULL;
    HRESULT hr;
    TRY(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                         &IID_IWICImagingFactory, (void **)&factory));
    TRY(IWICImagingFactory_CreateDecoderFromFilename(factory, path, NULL, GENERIC_READ,
          WICDecodeMetadataCacheOnLoad, &decoder));
    TRY(IWICBitmapDecoder_GetFrame(decoder, 0, &frame));
    TRY(IWICBitmapFrameDecode_GetSize(frame, width, height));
    if (!view_size_valid((int)*width, (int)*height)) { hr = E_INVALIDARG; goto done; }
    result = malloc((size_t)*width * *height * sizeof(*result));
    if (result == NULL) { hr = E_OUTOFMEMORY; goto done; }
    TRY(IWICImagingFactory_CreateFormatConverter(factory, &converter));
    TRY(IWICFormatConverter_Initialize(converter, (IWICBitmapSource *)frame,
          &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom));
    TRY(IWICFormatConverter_CopyPixels(converter, NULL, *width * 4U,
          *width * *height * 4U, (BYTE *)result));
    *pixels = result; result = NULL;
done:
    free(result);
    if (converter) IWICFormatConverter_Release(converter);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (factory) IWICImagingFactory_Release(factory);
    return hr;
}

static void render(const struct mandel_view *view, uint32_t *pixels)
{
    double real, imag, magnitude;
    int x, y, n;
    for (y = 0; y < view->height; ++y)
        for (x = 0; x < view->width; ++x) {
            view_coordinate(view, x + 0.5, y + 0.5, &real, &imag);
            n = mandel_escape_sample(real, imag, view->params.limit, view->params.escape_radius, NULL, &magnitude);
            pixels[(size_t)y * view->width + x] = view_color(view_smooth_iteration(n, magnitude), view->palette);
        }
}

static int compare_png_files(const wchar_t *a, const wchar_t *b)
{
    uint32_t *first = NULL, *second = NULL;
    UINT w1, h1, w2, h2;
    size_t i, count = 0;
    int equal = 0;
    HRESULT hr1 = read_png(a, &first, &w1, &h1), hr2 = read_png(b, &second, &w2, &h2);
    if (SUCCEEDED(hr1) && SUCCEEDED(hr2) && w1 == w2 && h1 == h2) {
        count = (size_t)w1 * h1;
        for (i = 0; i < count; ++i)
            if ((first[i] & 0xffffffU) != (second[i] & 0xffffffU)) break;
        equal = i == count;
    }
    free(first); free(second);
    if (equal) printf("PNG RGB pixels match exactly: %zu pixels.\n", count);
    else printf("PNG comparison failed (HRESULTs 0x%08lx, 0x%08lx).\n", (unsigned long)hr1, (unsigned long)hr2);
    return equal ? 0 : 1;
}

int wmain(int argc, wchar_t **argv)
{
    struct mandel_view view, loaded, unchanged;
    char text[MANDEL_CONFIG_CAPACITY], damaged[MANDEL_CONFIG_CAPACITY + 32];
    uint32_t *pixels, *again, *decoded = NULL;
    UINT width, height;
    size_t count, i;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int result;
    if (FAILED(hr)) return 1;
    if (argc == 4 && wcscmp(argv[1], L"--compare-png") == 0) {
        result = compare_png_files(argv[2], argv[3]);
        CoUninitialize(); return result;
    }
    mandel_defaults(&view.params);
    view.width = 3840; view.height = 2126; view.palette = 2;
    view.params.real = -1.35814260283019;
    view.params.imag = -0.0390835766633972;
    view.params.radius = 1.39698386e-10;
    view.params.limit = 18868;
    CHECK(files_format_view(&view, text, sizeof(text)));
    CHECK(files_parse_view(text, &loaded) && equal_view(&view, &loaded));
    CHECK(memcmp(&view.params.real, &loaded.params.real, sizeof(double)) == 0);
    CHECK(memcmp(&view.params.radius, &loaded.params.radius, sizeof(double)) == 0);
    CHECK(!files_format_view(&view, damaged, 8));
    unchanged = loaded;
    strcpy(damaged, text); damaged[15] = '9';
    CHECK(!files_parse_view(damaged, &loaded) && equal_view(&loaded, &unchanged));
    snprintf(damaged, sizeof(damaged), "%sr=2\n", text);
    CHECK(!files_parse_view(damaged, &loaded)); /* duplicate field */
    snprintf(damaged, sizeof(damaged), "%sunknown=1\n", text);
    CHECK(!files_parse_view(damaged, &loaded));
    strcpy(damaged, text); *strstr(damaged, "palette=") = '\0';
    CHECK(!files_parse_view(damaged, &loaded));
    CHECK(!files_parse_view("MandelbrotView=2\n", &loaded));
    strcpy(damaged, text); strstr(damaged, MANDEL_RENDERER_ID)[0] = 'X';
    CHECK(!files_parse_view(damaged, &loaded));
    snprintf(damaged, sizeof(damaged), "\xef\xbb\xbf%s", text);
    CHECK(files_parse_view(damaged, &loaded) && equal_view(&view, &loaded));

    CreateDirectoryW(L"test-output", NULL);
    mandel_defaults(&view.params);
    view.params.real = -0.5; view.params.radius = 1.1;
    view.width = 320; view.height = 180; view.palette = 1;
    count = (size_t)view.width * view.height;
    pixels = malloc(count * sizeof(*pixels)); again = malloc(count * sizeof(*again));
    if (pixels == NULL || again == NULL) { free(pixels); free(again); CoUninitialize(); return 1; }
    render(&view, pixels);
    CHECK(SUCCEEDED(files_save_view(L"test-output\\保存検証.mandel", &view)));
    CHECK(SUCCEEDED(files_load_view(L"test-output\\保存検証.mandel", &loaded)) && equal_view(&view, &loaded));
    render(&loaded, again);
    CHECK(memcmp(pixels, again, count * sizeof(*pixels)) == 0);
    hr = files_save_png(L"test-output\\保存検証.png", &view, pixels);
    if (FAILED(hr)) printf("PNG save HRESULT: 0x%08lx\n", (unsigned long)hr);
    CHECK(SUCCEEDED(hr));
    CHECK(SUCCEEDED(files_load_view(L"test-output\\保存検証.png", &loaded)) && equal_view(&view, &loaded));
    hr = read_png(L"test-output\\保存検証.png", &decoded, &width, &height);
    CHECK(SUCCEEDED(hr));
    if (SUCCEEDED(hr)) {
        CHECK(width == (UINT)view.width && height == (UINT)view.height);
        for (i = 0; i < count; ++i) if ((decoded[i] & 0xffffffU) != pixels[i]) break;
        CHECK(i == count);
    }
    free(decoded); decoded = NULL;
    render(&loaded, again);
    CHECK(memcmp(pixels, again, count * sizeof(*pixels)) == 0);
    CHECK(SUCCEEDED(files_save_png(L"test-output\\再現検証.png", &loaded, again)));
    CHECK(compare_png_files(L"test-output\\保存検証.png", L"test-output\\再現検証.png") == 0);
    unchanged = view; unchanged.width = 0;
    CHECK(FAILED(files_save_png(L"test-output\\保存検証.png", &unchanged, pixels)));
    CHECK(SUCCEEDED(files_load_view(L"test-output\\保存検証.png", &loaded)) && equal_view(&view, &loaded));
    CHECK(FAILED(files_load_view(L"test-output\\missing.mandel", &loaded)));
    free(pixels); free(again);
    CoUninitialize();
    if (failures) return 1;
    puts("All parameter precision, PNG metadata, Unicode path and pixel round-trip tests passed.");
    return 0;
}
