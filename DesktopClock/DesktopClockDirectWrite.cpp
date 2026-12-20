
//#define UNICODE
//#define _UNICODE
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <cmath>
#include <algorithm>
#include <vector>
#include <memory>
#include <cstdlib>

#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
using namespace Gdiplus;
ULONG_PTR g_gdiplusToken = 0;


#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

using Microsoft::WRL::ComPtr;

// ============================================================
// DesktopClock
// ============================================================

constexpr wchar_t APP_NAME[] = L"DesktopClock";

constexpr UINT WM_TRAY = WM_APP + 1;
constexpr int CLOCK_TIMER_ID = 1;

// Menu IDs
constexpr int CMD_TEXT_WHITE = 2001;
constexpr int CMD_TEXT_BLACK = 2002;
constexpr int CMD_TEXT_CYAN = 2003;
constexpr int CMD_TEXT_GREEN = 2004;
constexpr int CMD_TEXT_ORANGE = 2005;
constexpr int CMD_TEXT_PINK = 2006;
constexpr int CMD_TEXT_CUSTOM = 2007;

constexpr int CMD_STROKE_NONE = 2101;
constexpr int CMD_STROKE_THIN = 2102;
constexpr int CMD_STROKE_NORMAL = 2103;
constexpr int CMD_STROKE_THICK = 2104;
constexpr int CMD_STROKE_BLACK = 2110;
constexpr int CMD_STROKE_WHITE = 2111;
constexpr int CMD_STROKE_GRAY = 2112;
constexpr int CMD_STROKE_CUSTOM = 2113;

constexpr int CMD_SIZE_SMALL = 2201;
constexpr int CMD_SIZE_MEDIUM = 2202;
constexpr int CMD_SIZE_LARGE = 2203;

constexpr int CMD_FONT = 2301;
constexpr int CMD_RESET = 2302;
constexpr int CMD_ABOUT = 2303;
constexpr int CMD_QUIT = 2304;

constexpr int CMD_FONT_BOLD = 2310;
constexpr int CMD_FONT_ITALIC = 2311;

// ============================================================
// Settings
// ============================================================

struct Settings
{
    int x = 200;
    int y = 200;

    // Font
    std::wstring fontName = L"Segoe UI";
    REAL fontSize = 64.0f;

    // Font style
    int fontWeight = FW_NORMAL;
    bool italic = false;

    // Colors
    Color textColor = Color(255, 255, 255, 255);
    Color strokeColor = Color(255, 0, 0, 0);

    REAL strokeWidth = 3.0f;
};

struct FontCache
{
    ComPtr<IDWriteFontCollection> collection;
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteFont> font;
    ComPtr<IDWriteFontFace> fontFace;
    std::wstring fontName;
    int weight = -1;
    bool italic = false;
    REAL fontSize = -1.0f;
    bool valid = false;
};

struct GeometryCache
{
    ComPtr<ID2D1PathGeometry> geometry;
    std::wstring text;
    D2D1_RECT_F bounds = {};
    REAL strokeWidth = -1.0f;
    bool valid = false;
};

struct BrushCache
{
    ComPtr<ID2D1SolidColorBrush> textBrush;
    ComPtr<ID2D1SolidColorBrush> strokeBrush;
    ComPtr<ID2D1SolidColorBrush> shadowBrush;
    ARGB textColor = 0;
    ARGB strokeColor = 0;
    bool valid = false;
};

struct BitmapCache
{
    HBITMAP bitmap = nullptr;
    HBITMAP oldBitmap = nullptr;
    HDC memoryDC = nullptr;
    void* pixels = nullptr;
    int width = 0;
    int height = 0;
    bool valid = false;
};


// ============================================================
// Global variables
// ============================================================

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;

ComPtr<ID2D1Factory> g_d2dFactory;
ComPtr<IDWriteFactory> g_dwriteFactory;
ComPtr<ID2D1DCRenderTarget> g_d2dRenderTarget;

FontCache g_fontCache;
GeometryCache g_geometryCache;
BrushCache g_brushCache;
BitmapCache g_bitmapCache;

bool g_dragging = false;
POINT g_dragOffset = {};

Settings g_settings;

NOTIFYICONDATAW g_tray = {};

std::wstring g_iniPath;
std::wstring g_lastTime;

// ============================================================
// Utility
// ============================================================

DWRITE_FONT_STYLE GetDWriteStyle()
{
    return g_settings.italic
        ? DWRITE_FONT_STYLE_ITALIC
        : DWRITE_FONT_STYLE_NORMAL;
}

D2D1_COLOR_F ToD2DColor(const Color& color)
{
    return D2D1::ColorF(
        color.GetR() / 255.0f,
        color.GetG() / 255.0f,
        color.GetB() / 255.0f,
        color.GetA() / 255.0f);
}

HRESULT InitializeDirect2D()
{
    HRESULT hr;

    // Direct2D factory
    hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        g_d2dFactory.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // DirectWrite factory
    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(
            g_dwriteFactory.GetAddressOf()));

    if (FAILED(hr))
        return hr;

    // Direct2D DC render target
    D2D1_RENDER_TARGET_PROPERTIES properties =
        D2D1::RenderTargetProperties();

    properties.pixelFormat.format =
        DXGI_FORMAT_B8G8R8A8_UNORM;

    properties.pixelFormat.alphaMode =
        D2D1_ALPHA_MODE_PREMULTIPLIED;

    properties.usage =
        D2D1_RENDER_TARGET_USAGE_NONE;

    hr = g_d2dFactory->CreateDCRenderTarget(
        &properties,
        g_d2dRenderTarget.GetAddressOf());

    return hr;
}

DWRITE_FONT_WEIGHT GetDWriteWeight()
{
    int weight = std::clamp(
        g_settings.fontWeight,
        100,
        900);

    return static_cast<DWRITE_FONT_WEIGHT>(weight);
}

HRESULT UpdateFontCache()
{
    if (g_fontCache.valid &&
        g_fontCache.fontName == g_settings.fontName &&
        g_fontCache.weight == g_settings.fontWeight &&
        g_fontCache.italic == g_settings.italic &&
        g_fontCache.fontSize == g_settings.fontSize)
    {
        return S_OK;
    }

    g_fontCache = FontCache();

    HRESULT hr = g_dwriteFactory->GetSystemFontCollection(
        g_fontCache.collection.GetAddressOf());

    if (FAILED(hr))
        return hr;

    UINT32 familyIndex = 0;
    BOOL exists = FALSE;

    hr = g_fontCache.collection->FindFamilyName(
        g_settings.fontName.c_str(),
        &familyIndex,
        &exists);

    if (FAILED(hr) || !exists)
    {
        hr = g_fontCache.collection->FindFamilyName(
            L"Segoe UI",
            &familyIndex,
            &exists);

        if (FAILED(hr) || !exists)
            return E_FAIL;
    }

    hr = g_fontCache.collection->GetFontFamily(
        familyIndex,
        g_fontCache.family.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = g_fontCache.family->GetFirstMatchingFont(
        GetDWriteWeight(),
        DWRITE_FONT_STRETCH_NORMAL,
        g_settings.italic
        ? DWRITE_FONT_STYLE_ITALIC
        : DWRITE_FONT_STYLE_NORMAL,
        g_fontCache.font.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = g_fontCache.font->CreateFontFace(
        g_fontCache.fontFace.GetAddressOf());

    if (FAILED(hr))
        return hr;

    g_fontCache.fontName = g_settings.fontName;
    g_fontCache.weight = g_settings.fontWeight;
    g_fontCache.italic = g_settings.italic;
    g_fontCache.fontSize = g_settings.fontSize;
    g_fontCache.valid = true;

    g_geometryCache.valid = false;

    return S_OK;
}

HRESULT UpdateGeometryCache(
    const std::wstring& text)
{
    if (g_geometryCache.valid &&
        g_geometryCache.text == text &&
        g_geometryCache.strokeWidth == g_settings.strokeWidth)
    {
        return S_OK;
    }

    g_geometryCache = GeometryCache();

    if (!g_fontCache.valid)
        return E_FAIL;

    UINT32 count = (UINT32)text.size();

    if (count == 0)
        return E_INVALIDARG;

    std::vector<UINT32> codePoints(count);
    std::vector<UINT16> glyphIndices(count);
    std::vector<DWRITE_GLYPH_METRICS> metrics(count);
    std::vector<FLOAT> advances(count);
    std::vector<DWRITE_GLYPH_OFFSET> offsets(count);

    for (UINT32 i = 0; i < count; ++i)
        codePoints[i] = (UINT32)text[i];

    HRESULT hr = g_fontCache.fontFace->GetGlyphIndices(
        codePoints.data(),
        count,
        glyphIndices.data());

    if (FAILED(hr))
        return hr;

    hr = g_fontCache.fontFace->GetDesignGlyphMetrics(
        glyphIndices.data(),
        count,
        metrics.data(),
        FALSE);

    if (FAILED(hr))
        return hr;

    DWRITE_FONT_METRICS fontMetrics = {};

    g_fontCache.fontFace->GetMetrics(&fontMetrics);

    FLOAT scale =
        g_settings.fontSize /
        fontMetrics.designUnitsPerEm;

    for (UINT32 i = 0; i < count; ++i)
    {
        advances[i] =
            metrics[i].advanceWidth * scale;

        offsets[i].advanceOffset = 0.0f;

        offsets[i].ascenderOffset = 0.0f;
    }

    hr = g_d2dFactory->CreatePathGeometry(
        g_geometryCache.geometry.GetAddressOf());

    if (FAILED(hr))
        return hr;

    ComPtr<ID2D1GeometrySink> sink;

    hr = g_geometryCache.geometry->Open(
        sink.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = g_fontCache.fontFace->GetGlyphRunOutline(
        g_settings.fontSize,
        glyphIndices.data(),
        advances.data(),
        offsets.data(),
        count,
        FALSE,
        FALSE,
        sink.Get());

    if (FAILED(hr))
        return hr;

    hr = sink->Close();

    if (FAILED(hr))
        return hr;

    hr = g_geometryCache.geometry->GetBounds(
        nullptr,
        &g_geometryCache.bounds);

    if (FAILED(hr))
        return hr;

    g_geometryCache.text = text;
    g_geometryCache.strokeWidth =
        g_settings.strokeWidth;
    g_geometryCache.valid = true;

    return S_OK;
}

HRESULT UpdateBrushCache()
{
    ARGB textColor =
        g_settings.textColor.GetValue();

    ARGB strokeColor =
        g_settings.strokeColor.GetValue();

    if (g_brushCache.valid &&
        g_brushCache.textColor == textColor &&
        g_brushCache.strokeColor == strokeColor)
    {
        return S_OK;
    }

    g_brushCache = BrushCache();

    HRESULT hr = g_d2dRenderTarget->CreateSolidColorBrush(
        ToD2DColor(g_settings.textColor),
        g_brushCache.textBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = g_d2dRenderTarget->CreateSolidColorBrush(
        ToD2DColor(g_settings.strokeColor),
        g_brushCache.strokeBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = g_d2dRenderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.0f,
            0.0f,
            0.0f,
            110.0f / 255.0f),
        g_brushCache.shadowBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    g_brushCache.textColor = textColor;
    g_brushCache.strokeColor = strokeColor;
    g_brushCache.valid = true;

    return S_OK;
}

void ReleaseBitmapCache()
{
    if (g_bitmapCache.memoryDC)
    {
        if (g_bitmapCache.oldBitmap)
        {
            SelectObject(
                g_bitmapCache.memoryDC,
                g_bitmapCache.oldBitmap);
        }

        DeleteDC(g_bitmapCache.memoryDC);
    }

    if (g_bitmapCache.bitmap)
    {
        DeleteObject(g_bitmapCache.bitmap);
    }

    g_bitmapCache = BitmapCache();
}

HRESULT UpdateBitmapCache(
    int width,
    int height,
    HDC screenDC)
{
    if (g_bitmapCache.valid &&
        g_bitmapCache.width == width &&
        g_bitmapCache.height == height)
    {
        return S_OK;
    }

    ReleaseBitmapCache();

    g_bitmapCache.memoryDC =
        CreateCompatibleDC(screenDC);

    if (!g_bitmapCache.memoryDC)
        return HRESULT_FROM_WIN32(GetLastError());

    BITMAPINFO bitmapInfo = {};

    bitmapInfo.bmiHeader.biSize =
        sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    g_bitmapCache.bitmap = CreateDIBSection(
        screenDC,
        &bitmapInfo,
        DIB_RGB_COLORS,
        &g_bitmapCache.pixels,
        nullptr,
        0);

    if (!g_bitmapCache.bitmap ||
        !g_bitmapCache.pixels)
    {
        ReleaseBitmapCache();
        return E_FAIL;
    }

    g_bitmapCache.oldBitmap =
        (HBITMAP)SelectObject(
            g_bitmapCache.memoryDC,
            g_bitmapCache.bitmap);

    if (!g_bitmapCache.oldBitmap ||
        g_bitmapCache.oldBitmap == HGDI_ERROR)
    {
        g_bitmapCache.oldBitmap = nullptr;
        ReleaseBitmapCache();
        return E_FAIL;
    }

    g_bitmapCache.width = width;
    g_bitmapCache.height = height;
    g_bitmapCache.valid = true;

    return S_OK;
}

void ReleaseRendering()
{
    // Brush resources depend on render target.
    g_brushCache = BrushCache();

    // Geometry
    g_geometryCache = GeometryCache();

    // Font
    g_fontCache = FontCache();

    // Bitmap and DC
    ReleaseBitmapCache();

    // Direct2D
    g_d2dRenderTarget.Reset();

    // Factories
    g_dwriteFactory.Reset();

    g_d2dFactory.Reset();
}

HRESULT CreateClockGeometry(
    const std::wstring& text,
    ID2D1PathGeometry** outputGeometry,
    D2D1_RECT_F* outputBounds)
{
    if (!outputGeometry || !outputBounds)
        return E_INVALIDARG;

    *outputGeometry = nullptr;

    // --------------------------------------------------------
    // Font collection
    // --------------------------------------------------------

    ComPtr<IDWriteFontCollection> collection;

    HRESULT hr = g_dwriteFactory->GetSystemFontCollection(
        collection.GetAddressOf());

    if (FAILED(hr))
        return hr;

    UINT32 familyIndex = 0;
    BOOL exists = FALSE;

    hr = collection->FindFamilyName(
        g_settings.fontName.c_str(),
        &familyIndex,
        &exists);

    if (FAILED(hr) || !exists)
    {
        hr = collection->FindFamilyName(
            L"Segoe UI",
            &familyIndex,
            &exists);

        if (FAILED(hr) || !exists)
            return E_FAIL;
    }

    // --------------------------------------------------------
    // Font family
    // --------------------------------------------------------

    ComPtr<IDWriteFontFamily> family;

    hr = collection->GetFontFamily(
        familyIndex,
        family.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Font
    // --------------------------------------------------------

    ComPtr<IDWriteFont> font;

    hr = family->GetFirstMatchingFont(
        GetDWriteWeight(),
        DWRITE_FONT_STRETCH_NORMAL,
        GetDWriteStyle(),
        font.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Font face
    // --------------------------------------------------------

    ComPtr<IDWriteFontFace> fontFace;

    hr = font->CreateFontFace(
        fontFace.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Convert characters to glyph indices
    // --------------------------------------------------------

    UINT32 count = (UINT32)text.size();

    if (count == 0)
        return E_INVALIDARG;

    std::vector<UINT32> codePoints(count);

    std::vector<UINT16> glyphIndices(count);

    std::vector<FLOAT> advances(count);

    std::vector<DWRITE_GLYPH_OFFSET> offsets(count);

    for (UINT32 i = 0; i < count; ++i)
        codePoints[i] = (UINT32)text[i];

    hr = fontFace->GetGlyphIndices(
        codePoints.data(),
        count,
        glyphIndices.data());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Glyph metrics
    // --------------------------------------------------------

    std::vector<DWRITE_GLYPH_METRICS> glyphMetrics(count);

    hr = fontFace->GetDesignGlyphMetrics(
        glyphIndices.data(),
        count,
        glyphMetrics.data(),
        FALSE);

    if (FAILED(hr))
        return hr;

    DWRITE_FONT_METRICS fontMetrics = {};

    fontFace->GetMetrics(&fontMetrics);

    FLOAT emSize = g_settings.fontSize;

    FLOAT scale =
        emSize / fontMetrics.designUnitsPerEm;

    for (UINT32 i = 0; i < count; ++i)
    {
        advances[i] =
            glyphMetrics[i].advanceWidth * scale;

        offsets[i].advanceOffset = 0.0f;
        offsets[i].ascenderOffset = 0.0f;
    }

    // --------------------------------------------------------
    // Create geometry
    // --------------------------------------------------------

    ComPtr<ID2D1PathGeometry> geometry;

    hr = g_d2dFactory->CreatePathGeometry(
        geometry.GetAddressOf());

    if (FAILED(hr))
        return hr;

    ComPtr<ID2D1GeometrySink> sink;

    hr = geometry->Open(
        sink.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Glyph run
    // --------------------------------------------------------

    hr = fontFace->GetGlyphRunOutline(
        emSize,
        glyphIndices.data(),
        advances.data(),
        offsets.data(),
        count,
        FALSE,
        FALSE,
        sink.Get());

    if (FAILED(hr))
        return hr;

    hr = sink->Close();

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Geometry bounds
    // --------------------------------------------------------

    hr = geometry->GetBounds(
        nullptr,
        outputBounds);

    if (FAILED(hr))
        return hr;

    *outputGeometry = geometry.Detach();

    return S_OK;
}

ComPtr<IDWriteTextFormat> CreateClockTextFormat()
{
    ComPtr<IDWriteTextFormat> format;

    HRESULT hr = g_dwriteFactory->CreateTextFormat(
        g_settings.fontName.c_str(),
        nullptr,
        GetDWriteWeight(),
        GetDWriteStyle(),
        DWRITE_FONT_STRETCH_NORMAL,
        g_settings.fontSize,
        L"ja-JP",
        format.GetAddressOf());

    if (FAILED(hr))
        return nullptr;

    return format;
}

std::wstring GetIniPath()
{
    wchar_t path[MAX_PATH] = {};

    GetModuleFileNameW(nullptr, path, MAX_PATH);

    std::wstring result(path);

    size_t pos = result.find_last_of(L'.');

    if (pos != std::wstring::npos)
        result = result.substr(0, pos);

    return result + L".ini";
}

// ============================================================
// Settings save
// ============================================================

void SaveSettings()
{
    wchar_t buffer[128];

    wsprintfW(buffer, L"%d", g_settings.x);

    WritePrivateProfileStringW(
        L"Window",
        L"X",
        buffer,
        g_iniPath.c_str());

    wsprintfW(buffer, L"%d", g_settings.y);

    WritePrivateProfileStringW(
        L"Window",
        L"Y",
        buffer,
        g_iniPath.c_str());

    // Font name
    WritePrivateProfileStringW(
        L"Font",
        L"Name",
        g_settings.fontName.c_str(),
        g_iniPath.c_str());

    // Font size
    swprintf_s(
        buffer,
        L"%.2f",
        g_settings.fontSize);

    WritePrivateProfileStringW(
        L"Font",
        L"Size",
        buffer,
        g_iniPath.c_str());

    // Font weight
    swprintf_s(
        buffer,
        L"%d",
        g_settings.fontWeight);

    WritePrivateProfileStringW(
        L"Font",
        L"Weight",
        buffer,
        g_iniPath.c_str());

    // Italic
    WritePrivateProfileStringW(
        L"Font",
        L"Italic",
        g_settings.italic ? L"1" : L"0",
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%.2f",
        g_settings.strokeWidth);

    WritePrivateProfileStringW(
        L"Style",
        L"StrokeWidth",
        buffer,
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%08X",
        g_settings.textColor.GetValue());

    WritePrivateProfileStringW(
        L"Style",
        L"TextColor",
        buffer,
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%08X",
        g_settings.strokeColor.GetValue());

    WritePrivateProfileStringW(
        L"Style",
        L"StrokeColor",
        buffer,
        g_iniPath.c_str());
}

// ============================================================
// Settings load
// ============================================================

void LoadSettings()
{
    g_settings.x = GetPrivateProfileIntW(
        L"Window",
        L"X",
        200,
        g_iniPath.c_str());

    g_settings.y = GetPrivateProfileIntW(
        L"Window",
        L"Y",
        200,
        g_iniPath.c_str());

    wchar_t buffer[256] = {};

    // Font name
    GetPrivateProfileStringW(
        L"Font",
        L"Name",
        L"Segoe UI",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.fontName = buffer;

    // Font size
    GetPrivateProfileStringW(
        L"Font",
        L"Size",
        L"64",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.fontSize =
        std::max(1.0f, (REAL)_wtof(buffer));

    // Font weight
    g_settings.fontWeight =
        GetPrivateProfileIntW(
            L"Font",
            L"Weight",
            FW_NORMAL,
            g_iniPath.c_str());

    g_settings.fontWeight =
        std::clamp(
            g_settings.fontWeight,
            (int)FW_DONTCARE,
            (int)FW_HEAVY);

    // Italic
    g_settings.italic =
        GetPrivateProfileIntW(
            L"Font",
            L"Italic",
            0,
            g_iniPath.c_str()) != 0;

    GetPrivateProfileStringW(
        L"Style",
        L"StrokeWidth",
        L"3",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.strokeWidth =
        std::clamp(
            (REAL)_wtof(buffer),
            0.0f,
            30.0f);

    GetPrivateProfileStringW(
        L"Style",
        L"TextColor",
        L"FFFFFFFF",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.textColor =
        Color((ARGB)wcstoul(buffer, nullptr, 16));

    GetPrivateProfileStringW(
        L"Style",
        L"StrokeColor",
        L"FF000000",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.strokeColor =
        Color((ARGB)wcstoul(buffer, nullptr, 16));
}

// ============================================================
// End of Part 1
// Next: Monitor handling and GDI+ rendering
// ============================================================


// ============================================================
// Monitor handling
// ============================================================

struct MonitorCheck
{
    RECT rect;
    bool visible = false;
};

BOOL CALLBACK CheckMonitor(
    HMONITOR,
    HDC,
    LPRECT monitorRect,
    LPARAM parameter)
{
    auto* check =
        reinterpret_cast<MonitorCheck*>(parameter);

    RECT intersection;

    if (IntersectRect(
        &intersection,
        &check->rect,
        monitorRect))
    {
        int width =
            intersection.right - intersection.left;

        int height =
            intersection.bottom - intersection.top;

        if (width >= 50 && height >= 50)
            check->visible = true;
    }

    return TRUE;
}

void ValidateWindowPosition()
{
    if (!g_window)
        return;

    RECT rect = {};

    GetWindowRect(g_window, &rect);

    MonitorCheck check;
    check.rect = rect;

    EnumDisplayMonitors(
        nullptr,
        nullptr,
        CheckMonitor,
        reinterpret_cast<LPARAM>(&check));

    if (check.visible)
        return;

    POINT center = {
        GetSystemMetrics(SM_CXSCREEN) / 2,
        GetSystemMetrics(SM_CYSCREEN) / 2
    };

    HMONITOR monitor = MonitorFromPoint(
        center,
        MONITOR_DEFAULTTOPRIMARY);

    MONITORINFO info = {};
    info.cbSize = sizeof(info);

    GetMonitorInfoW(monitor, &info);

    g_settings.x = info.rcWork.left + 40;
    g_settings.y = info.rcWork.top + 40;

    SetWindowPos(
        g_window,
        HWND_TOPMOST,
        g_settings.x,
        g_settings.y,
        rect.right - rect.left,
        rect.bottom - rect.top,
        SWP_NOACTIVATE);

    SaveSettings();
}

// ============================================================
// Time
// ============================================================

std::wstring GetCurrentTimeString()
{
    SYSTEMTIME time;

    GetLocalTime(&time);

    wchar_t buffer[32];

    swprintf_s(
        buffer,
        L"%02d:%02d:%02d",
        time.wHour,
        time.wMinute,
        time.wSecond);

    return buffer;
}

// ============================================================
// Clock rendering
// ============================================================

void RenderClock()
{
    if (!g_window ||
        !g_d2dRenderTarget ||
        !g_d2dFactory ||
        !g_dwriteFactory)
        return;

    std::wstring time = GetCurrentTimeString();

    // --------------------------------------------------------
    // Update FontCache
    // --------------------------------------------------------

    if (FAILED(UpdateFontCache()))
        return;

    // --------------------------------------------------------
    // Update GeometryCache
    // --------------------------------------------------------

    if (FAILED(UpdateGeometryCache(time)))
        return;

    // --------------------------------------------------------
    // Calculate layout
    // --------------------------------------------------------

    D2D1_RECT_F bounds =
        g_geometryCache.bounds;

    REAL margin =
        g_settings.strokeWidth * 2.0f + 12.0f;

    REAL textWidth =
        bounds.right - bounds.left;

    REAL textHeight =
        bounds.bottom - bounds.top;

    int width = (int)ceil(
        textWidth + margin * 2.0f + 8.0f);

    int height = (int)ceil(
        textHeight + margin * 2.0f + 8.0f);

    width = std::max(width, 100);

    height = std::max(height, 50);

    REAL offsetX = margin - bounds.left;

    REAL offsetY = margin - bounds.top;

    // --------------------------------------------------------
    // Screen DC
    // --------------------------------------------------------

    HDC screenDC = GetDC(nullptr);

    if (!screenDC)
        return;

    // --------------------------------------------------------
    // Update BitmapCache
    // --------------------------------------------------------

    HRESULT hr = UpdateBitmapCache(
        width,
        height,
        screenDC);

    if (FAILED(hr))
    {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    // --------------------------------------------------------
    // Bind Direct2D target
    // --------------------------------------------------------

    RECT renderRect = {
        0,
        0,
        width,
        height
    };

    hr = g_d2dRenderTarget->BindDC(
        g_bitmapCache.memoryDC,
        &renderRect);

    if (FAILED(hr))
    {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    // --------------------------------------------------------
    // Update BrushCache
    // --------------------------------------------------------

    hr = UpdateBrushCache();

    if (FAILED(hr))
    {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    // --------------------------------------------------------
    // Clear bitmap
    // --------------------------------------------------------

    ZeroMemory(
        g_bitmapCache.pixels,
        (size_t)width * height * 4);

    // --------------------------------------------------------
    // Begin drawing
    // --------------------------------------------------------

    g_d2dRenderTarget->BeginDraw();

    g_d2dRenderTarget->SetAntialiasMode(
        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    g_d2dRenderTarget->Clear(
        D2D1::ColorF(0, 0, 0, 0));

    // --------------------------------------------------------
    // Shadow
    // --------------------------------------------------------

    g_d2dRenderTarget->SetTransform(
        D2D1::Matrix3x2F::Translation(
            offsetX,
            offsetY + 2.0f));

    if (g_settings.strokeWidth > 0.0f)
    {
        g_d2dRenderTarget->DrawGeometry(
            g_geometryCache.geometry.Get(),
            g_brushCache.shadowBrush.Get(),
            g_settings.strokeWidth + 2.0f);
    }

    g_d2dRenderTarget->FillGeometry(
        g_geometryCache.geometry.Get(),
        g_brushCache.shadowBrush.Get());

    // --------------------------------------------------------
    // Outline
    // --------------------------------------------------------

    g_d2dRenderTarget->SetTransform(
        D2D1::Matrix3x2F::Translation(
            offsetX,
            offsetY));

    if (g_settings.strokeWidth > 0.0f)
    {
        g_d2dRenderTarget->DrawGeometry(
            g_geometryCache.geometry.Get(),
            g_brushCache.strokeBrush.Get(),
            g_settings.strokeWidth);
    }

    // --------------------------------------------------------
    // Text
    // --------------------------------------------------------

    g_d2dRenderTarget->FillGeometry(
        g_geometryCache.geometry.Get(),
        g_brushCache.textBrush.Get());

    // Restore transform
    g_d2dRenderTarget->SetTransform(
        D2D1::Matrix3x2F::Identity());

    // --------------------------------------------------------
    // End drawing
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->EndDraw();

    if (hr == D2DERR_RECREATE_TARGET)
    {
        // Release target-dependent resources.
        g_brushCache = BrushCache();

        g_d2dRenderTarget.Reset();

        // Recreate render target.
        D2D1_RENDER_TARGET_PROPERTIES properties =
            D2D1::RenderTargetProperties();

        properties.pixelFormat.format =
            DXGI_FORMAT_B8G8R8A8_UNORM;

        properties.pixelFormat.alphaMode =
            D2D1_ALPHA_MODE_PREMULTIPLIED;

        HRESULT recreateHR =
            g_d2dFactory->CreateDCRenderTarget(
                &properties,
                g_d2dRenderTarget.GetAddressOf());

        ReleaseDC(nullptr, screenDC);

        if (SUCCEEDED(recreateHR))
            RenderClock();

        return;
    }

    if (FAILED(hr))
    {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    // --------------------------------------------------------
    // Update layered window
    // --------------------------------------------------------

    POINT source = { 0, 0 };

    SIZE size = {
        width,
        height
    };

    POINT destination = {
        g_settings.x,
        g_settings.y
    };

    BLENDFUNCTION blend = {};

    blend.BlendOp = AC_SRC_OVER;

    blend.SourceConstantAlpha = 255;

    blend.AlphaFormat = AC_SRC_ALPHA;

    BOOL result = UpdateLayeredWindow(
        g_window,
        screenDC,
        &destination,
        &size,
        g_bitmapCache.memoryDC,
        &source,
        0,
        &blend,
        ULW_ALPHA);

    if (result)
    {
        SetWindowPos(
            g_window,
            HWND_TOPMOST,
            g_settings.x,
            g_settings.y,
            width,
            height,
            SWP_NOACTIVATE |
            SWP_SHOWWINDOW);

        g_lastTime = time;
    }

    ReleaseDC(nullptr, screenDC);
}

// ------------------------------------------------------------
// Font changed
// ------------------------------------------------------------

void InvalidateFontCache()
{
    g_fontCache.valid = false;

    g_geometryCache.valid = false;
}

// ------------------------------------------------------------
// Geometry changed
// ------------------------------------------------------------

void InvalidateGeometryCache()
{
    g_geometryCache.valid = false;
}

// ------------------------------------------------------------
// Brush changed
// ------------------------------------------------------------

void InvalidateBrushCache()
{
    g_brushCache.valid = false;
}


// ============================================================
// Clock update
// ============================================================

void UpdateClock()
{
    std::wstring current = GetCurrentTimeString();

    if (current != g_lastTime)
    {
        RenderClock();
    }
}

// ============================================================
// End of Part 2
// Next: Color picker, font dialog and menus
// ============================================================


// ============================================================
// Color selection
// ============================================================

void ChooseTextColor()
{
    static COLORREF customColors[16] = {};

    CHOOSECOLORW dialog = {};

    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;

    dialog.rgbResult = RGB(
        g_settings.textColor.GetR(),
        g_settings.textColor.GetG(),
        g_settings.textColor.GetB());

    dialog.lpCustColors = customColors;

    dialog.Flags =
        CC_FULLOPEN |
        CC_RGBINIT;

    if (ChooseColorW(&dialog))
    {
        g_settings.textColor = Color(
            255,
            GetRValue(dialog.rgbResult),
            GetGValue(dialog.rgbResult),
            GetBValue(dialog.rgbResult));

        RenderClock();
        SaveSettings();
    }
}

// ============================================================
// Stroke color selection
// ============================================================

void ChooseStrokeColor()
{
    static COLORREF customColors[16] = {};

    CHOOSECOLORW dialog = {};

    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;

    dialog.rgbResult = RGB(
        g_settings.strokeColor.GetR(),
        g_settings.strokeColor.GetG(),
        g_settings.strokeColor.GetB());

    dialog.lpCustColors = customColors;

    dialog.Flags =
        CC_FULLOPEN |
        CC_RGBINIT;

    if (ChooseColorW(&dialog))
    {
        g_settings.strokeColor = Color(
            255,
            GetRValue(dialog.rgbResult),
            GetGValue(dialog.rgbResult),
            GetBValue(dialog.rgbResult));

        RenderClock();
        SaveSettings();
    }
}

// ============================================================
// Font selection
// ============================================================

void ChooseFontDialog()
{
    LOGFONTW logFont = {};

    // --------------------------------------------------------
    // Restore previous font settings
    // --------------------------------------------------------

    wcsncpy_s(
        logFont.lfFaceName,
        LF_FACESIZE,
        g_settings.fontName.c_str(),
        _TRUNCATE);

    logFont.lfHeight =
        -(int)(
            g_settings.fontSize * 96.0f / 72.0f);

    logFont.lfWeight =
        g_settings.fontWeight;

    logFont.lfItalic =
        g_settings.italic ? TRUE : FALSE;

    logFont.lfCharSet = DEFAULT_CHARSET;

    // --------------------------------------------------------
    // Font dialog
    // --------------------------------------------------------

    CHOOSEFONTW dialog = {};

    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;
    dialog.lpLogFont = &logFont;

    dialog.iPointSize =
        (int)(g_settings.fontSize * 10.0f);

    dialog.Flags =
        CF_SCREENFONTS |
        CF_INITTOLOGFONTSTRUCT |
        CF_EFFECTS;

    // --------------------------------------------------------
    // Execute dialog
    // --------------------------------------------------------

    if (!ChooseFontW(&dialog))
        return;

    // --------------------------------------------------------
    // Validate returned font name
    // --------------------------------------------------------

    if (logFont.lfFaceName[0] != L'\0')
    {
        g_settings.fontName =
            logFont.lfFaceName;
    }

    // --------------------------------------------------------
    // Save font size
    // --------------------------------------------------------

    g_settings.fontSize =
        std::max(
            1.0f,
            (REAL)(dialog.iPointSize / 10.0f));

    // --------------------------------------------------------
    // Save font weight
    // --------------------------------------------------------

    g_settings.fontWeight =
        std::clamp(
            (int)logFont.lfWeight,
            (int)FW_DONTCARE,
            (int)FW_HEAVY);

    // --------------------------------------------------------
    // Save italic
    // --------------------------------------------------------

    g_settings.italic =
        (logFont.lfItalic != FALSE);

    // --------------------------------------------------------
    // Update
    // --------------------------------------------------------

    InvalidateFontCache();
    RenderClock();
    SaveSettings();
}

// ============================================================
// Menu construction helper
// ============================================================

void AddItem(
    HMENU menu,
    UINT id,
    const wchar_t* text)
{
    AppendMenuW(
        menu,
        MF_STRING,
        id,
        text);
}

// ============================================================
// Context menu construction
// ============================================================

HMENU CreateContextMenu()
{
    HMENU menu = CreatePopupMenu();

    if (!menu)
        return nullptr;

    // --------------------------------------------------------
    // Text color menu
    // --------------------------------------------------------

    HMENU colorMenu = CreatePopupMenu();

    AddItem(
        colorMenu,
        CMD_TEXT_WHITE,
        L"ホワイト");

    AddItem(
        colorMenu,
        CMD_TEXT_BLACK,
        L"ブラック");

    AddItem(
        colorMenu,
        CMD_TEXT_CYAN,
        L"シアン");

    AddItem(
        colorMenu,
        CMD_TEXT_GREEN,
        L"グリーン");

    AddItem(
        colorMenu,
        CMD_TEXT_ORANGE,
        L"オレンジ");

    AddItem(
        colorMenu,
        CMD_TEXT_PINK,
        L"ピンク");

    AppendMenuW(
        colorMenu,
        MF_SEPARATOR,
        0,
        nullptr);

    AddItem(
        colorMenu,
        CMD_TEXT_CUSTOM,
        L"カスタムカラーを選択...");

    AppendMenuW(
        menu,
        MF_POPUP,
        (UINT_PTR)colorMenu,
        L"文字色");

    // --------------------------------------------------------
    // Stroke menu
    // --------------------------------------------------------

    HMENU strokeMenu = CreatePopupMenu();

    AddItem(
        strokeMenu,
        CMD_STROKE_NONE,
        L"太さ: なし");

    AddItem(
        strokeMenu,
        CMD_STROKE_THIN,
        L"太さ: 細い (1.5pt)");

    AddItem(
        strokeMenu,
        CMD_STROKE_NORMAL,
        L"太さ: 標準 (3.0pt)");

    AddItem(
        strokeMenu,
        CMD_STROKE_THICK,
        L"太さ: 太い (5.0pt)");

    AppendMenuW(
        strokeMenu,
        MF_SEPARATOR,
        0,
        nullptr);

    AddItem(
        strokeMenu,
        CMD_STROKE_BLACK,
        L"色: ブラック");

    AddItem(
        strokeMenu,
        CMD_STROKE_WHITE,
        L"色: ホワイト");

    AddItem(
        strokeMenu,
        CMD_STROKE_GRAY,
        L"色: ダークグレー");

    AddItem(
        strokeMenu,
        CMD_STROKE_CUSTOM,
        L"輪郭のカスタムカラーを選択...");

    AppendMenuW(
        menu,
        MF_POPUP,
        (UINT_PTR)strokeMenu,
        L"輪郭線");

    // --------------------------------------------------------
    // Font size menu
    // --------------------------------------------------------

    HMENU sizeMenu = CreatePopupMenu();

    AddItem(
        sizeMenu,
        CMD_SIZE_SMALL,
        L"小 (40pt)");

    AddItem(
        sizeMenu,
        CMD_SIZE_MEDIUM,
        L"中 (64pt)");

    AddItem(
        sizeMenu,
        CMD_SIZE_LARGE,
        L"大 (96pt)");

    AppendMenuW(
        menu,
        MF_POPUP,
        (UINT_PTR)sizeMenu,
        L"サイズ");

    // --------------------------------------------------------
    // Font panel
    // --------------------------------------------------------

    AddItem(
        menu,
        CMD_FONT,
        L"フォントを選択...");
    /*
    AddItem(
        menu,
        CMD_FONT_ITALIC,
        g_settings.italic
        ? L"斜体: ON"
        : L"斜体: OFF");
    */

    AppendMenuW(
        menu,
        MF_SEPARATOR,
        0,
        nullptr);

    // --------------------------------------------------------
    // Reset settings
    // --------------------------------------------------------

    AddItem(
        menu,
        CMD_RESET,
        L"設定を初期状態に戻す");

    // --------------------------------------------------------
    // About
    // --------------------------------------------------------

    AddItem(
        menu,
        CMD_ABOUT,
        L"DesktopClock について");

    AppendMenuW(
        menu,
        MF_SEPARATOR,
        0,
        nullptr);

    // --------------------------------------------------------
    // Quit
    // --------------------------------------------------------

    AddItem(
        menu,
        CMD_QUIT,
        L"時計を終了");

    return menu;
}

// ============================================================
// End of Part 3
// Next: Menu commands, tray icon and window procedure
// ============================================================


// ============================================================
// Menu commands: Text color
// ============================================================

void SetTextColor(BYTE r, BYTE g, BYTE b)
{
    g_settings.textColor =
        Color(255, r, g, b);

    InvalidateBrushCache();

    RenderClock();
    SaveSettings();
}

// ============================================================
// Menu commands: Stroke color
// ============================================================

void SetStrokeColor(BYTE r, BYTE g, BYTE b)
{
    g_settings.strokeColor =
        Color(255, r, g, b);

    InvalidateBrushCache();

    RenderClock();
    SaveSettings();
}

// ============================================================
// Reset settings
// ============================================================

void ResetSettings()
{
    g_settings = Settings();

    RenderClock();
    SaveSettings();
}

// ============================================================
// About dialog
// ============================================================

void ShowAbout()
{
    MessageBoxW(
        g_window,
        L"DesktopClock for Windows\n\n"
        L"Native Win32 / GDI+ Desktop Clock",
        L"DesktopClock について",
        MB_OK | MB_ICONINFORMATION);
}

// ============================================================
// Menu command processing
// ============================================================

void HandleCommand(UINT command)
{
    switch (command)
    {
    // --------------------------------------------------------
    // Text color
    // --------------------------------------------------------

    case CMD_TEXT_WHITE:
        SetTextColor(255, 255, 255);
        break;

    case CMD_TEXT_BLACK:
        SetTextColor(0, 0, 0);
        break;

    case CMD_TEXT_CYAN:
        SetTextColor(0, 255, 255);
        break;

    case CMD_TEXT_GREEN:
        SetTextColor(0, 255, 0);
        break;

    case CMD_TEXT_ORANGE:
        SetTextColor(255, 165, 0);
        break;

    case CMD_TEXT_PINK:
        SetTextColor(255, 105, 180);
        break;

    case CMD_TEXT_CUSTOM:
        ChooseTextColor();
        return;

    // --------------------------------------------------------
    // Stroke width
    // --------------------------------------------------------

    case CMD_STROKE_NONE:
        g_settings.strokeWidth = 0;
        InvalidateGeometryCache();
        break;

    case CMD_STROKE_THIN:
        g_settings.strokeWidth = 1.5f;
        InvalidateGeometryCache();
        break;

    case CMD_STROKE_NORMAL:
        g_settings.strokeWidth = 3.0f;
        InvalidateGeometryCache();
        break;

    case CMD_STROKE_THICK:
        g_settings.strokeWidth = 5.0f;
        InvalidateGeometryCache();
        break;

    // --------------------------------------------------------
    // Stroke color
    // --------------------------------------------------------

    case CMD_STROKE_BLACK:
        SetStrokeColor(0, 0, 0);
        return;

    case CMD_STROKE_WHITE:
        SetStrokeColor(255, 255, 255);
        return;

    case CMD_STROKE_GRAY:
        SetStrokeColor(64, 64, 64);
        return;

    case CMD_STROKE_CUSTOM:
        ChooseStrokeColor();
        return;

    // --------------------------------------------------------
    // Font size
    // --------------------------------------------------------

    case CMD_SIZE_SMALL:
        g_settings.fontSize = 40;
        InvalidateFontCache();
        break;

    case CMD_SIZE_MEDIUM:
        g_settings.fontSize = 64;
        InvalidateFontCache();
        break;

    case CMD_SIZE_LARGE:
        g_settings.fontSize = 96;
        InvalidateFontCache();
        break;

    // --------------------------------------------------------
    // Font selection
    // --------------------------------------------------------

    case CMD_FONT:
        ChooseFontDialog();
        return;


    case CMD_FONT_ITALIC:
        g_settings.italic = !g_settings.italic;
        InvalidateFontCache();
        break;

    // --------------------------------------------------------
    // Reset
    // --------------------------------------------------------

    case CMD_RESET:
        ResetSettings();
        return;

    // --------------------------------------------------------
    // About
    // --------------------------------------------------------

    case CMD_ABOUT:
        ShowAbout();
        return;

    // --------------------------------------------------------
    // Quit
    // --------------------------------------------------------

    case CMD_QUIT:
        PostMessageW(
            g_window,
            WM_CLOSE,
            0,
            0);

        return;

    default:
        return;
    }

    RenderClock();
    SaveSettings();
}

// ============================================================
// Tray icon
// ============================================================

void AddTrayIcon()
{
    ZeroMemory(
        &g_tray,
        sizeof(g_tray));

    g_tray.cbSize =
        sizeof(g_tray);

    g_tray.hWnd =
        g_window;

    g_tray.uID = 1;

    g_tray.uFlags =
        NIF_ICON |
        NIF_MESSAGE |
        NIF_TIP;

    g_tray.uCallbackMessage =
        WM_TRAY;

    g_tray.hIcon = LoadIconW(
        nullptr,
        IDI_APPLICATION);

    wcscpy_s(
        g_tray.szTip,
        L"DesktopClock");

    Shell_NotifyIconW(
        NIM_ADD,
        &g_tray);
}

// ============================================================
// Remove tray icon
// ============================================================

void RemoveTrayIcon()
{
    Shell_NotifyIconW(
        NIM_DELETE,
        &g_tray);
}

// ============================================================
// Context menu display
// ============================================================

void ShowContextMenu()
{
    HMENU menu = CreateContextMenu();

    if (!menu)
        return;

    POINT point;

    GetCursorPos(&point);

    SetForegroundWindow(g_window);

    TrackPopupMenu(
        menu,
        TPM_RIGHTBUTTON |
        TPM_BOTTOMALIGN |
        TPM_LEFTALIGN,
        point.x,
        point.y,
        0,
        g_window,
        nullptr);

    DestroyMenu(menu);

    PostMessageW(
        g_window,
        WM_NULL,
        0,
        0);
}

// ============================================================
// Window procedure
// ============================================================

LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (message)
    {
    // --------------------------------------------------------
    // Mouse hit test
    // Allows dragging the clock window.
    // --------------------------------------------------------

    case WM_NCHITTEST:
    {
        return HTCLIENT;
    }

    case WM_LBUTTONDOWN:
    {
        POINT point;
        GetCursorPos(&point);
        RECT rect;
        GetWindowRect(hwnd, &rect);
        g_dragOffset.x = point.x - rect.left;
        g_dragOffset.y = point.y - rect.top;
        g_dragging = true;
        SetCapture(hwnd);
        return 0;
    }

    case WM_LBUTTONUP:
    {
        if (g_dragging)
        {
            g_dragging = false;
            ReleaseCapture();
            SaveSettings();
        }
        return 0;
    }

    case WM_CAPTURECHANGED:
    {
        g_dragging = false;
        return 0;
    }

    case WM_MOUSEMOVE:
    {
        if (g_dragging)
        {
            POINT point;
            GetCursorPos(&point);
            int newX = point.x - g_dragOffset.x;
            int newY = point.y - g_dragOffset.y;
            SetWindowPos(hwnd, HWND_TOPMOST, newX, newY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            g_settings.x = newX;
            g_settings.y = newY;
        }
        return 0;
    }

    case WM_RBUTTONUP:
    {
        POINT point;
        GetCursorPos(&point);
        
        HMENU menu = CreateContextMenu();
        if (menu)
        {
            SetForegroundWindow(hwnd);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN, point.x, point.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            PostMessageW(hwnd, WM_NULL, 0, 0);
        }
        return 0;
    }

    // --------------------------------------------------------
    // Window movement
    // --------------------------------------------------------

    case WM_MOVE:
    {
        RECT rect = {};

        GetWindowRect(hwnd, &rect);

        g_settings.x = rect.left;
        g_settings.y = rect.top;

        SaveSettings();

        return 0;
    }

    // --------------------------------------------------------
    // Clock timer
    // --------------------------------------------------------

    case WM_TIMER:

        if (wParam == CLOCK_TIMER_ID)
            UpdateClock();

        return 0;

    // --------------------------------------------------------
    // System time changed
    // --------------------------------------------------------

    case WM_TIMECHANGE:

        g_lastTime.clear();

        RenderClock();

        return 0;

    // --------------------------------------------------------
    // Display configuration changed
    // --------------------------------------------------------

    case WM_DISPLAYCHANGE:

        ValidateWindowPosition();

        RenderClock();

        return 0;

    // --------------------------------------------------------
    // Resume from sleep
    // --------------------------------------------------------

    case WM_POWERBROADCAST:

        if (wParam == PBT_APMRESUMEAUTOMATIC ||
            wParam == PBT_APMRESUMECRITICAL)
        {
            g_lastTime.clear();

            RenderClock();
        }

        return TRUE;

    // --------------------------------------------------------
    // Tray icon messages
    // --------------------------------------------------------

    case WM_TRAY:

        if (LOWORD(lParam) == WM_RBUTTONUP ||
            LOWORD(lParam) == WM_CONTEXTMENU ||
            LOWORD(lParam) == WM_LBUTTONDBLCLK)
        {
            ShowContextMenu();
        }

        return 0;

    // --------------------------------------------------------
    // Menu commands
    // --------------------------------------------------------

    case WM_COMMAND:

        HandleCommand(
            LOWORD(wParam));

        return 0;

    // --------------------------------------------------------
    // Right-click on clock window
    // --------------------------------------------------------
/*
    case WM_CONTEXTMENU:
    {
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (point.x == -1 && point.y == -1)
        {
            GetCursorPos(&point);
        }
        HMENU menu = CreateContextMenu();
        if (menu)
        {
            SetForegroundWindow(hwnd);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN, point.x, point.y, 0, hwnd, nullptr);
            PostMessageW(hwnd, WM_NULL, 0, 0);
        }
        return 0;
    }
*/
    // --------------------------------------------------------
    // Close window
    // --------------------------------------------------------

    case WM_CLOSE:

        DestroyWindow(hwnd);

        return 0;

    // --------------------------------------------------------
    // Destroy window
    // --------------------------------------------------------

    case WM_DESTROY:

        KillTimer(
            hwnd,
            CLOCK_TIMER_ID);

        RemoveTrayIcon();

        ReleaseRendering();

        PostQuitMessage(0);

        return 0;
    }

    return DefWindowProcW(
        hwnd,
        message,
        wParam,
        lParam);
}

// ============================================================
// End of Part 4
// Next: WinMain and application initialization
// ============================================================


// ============================================================
// Application entry point
// ============================================================

int WINAPI wWinMain(
    HINSTANCE instance,
    HINSTANCE,
    PWSTR,
    int)
{
    // --------------------------------------------------------
    // Global initialization
    // --------------------------------------------------------

    g_instance = instance;

    // Settings file path
    g_iniPath = GetIniPath();

    // Load saved settings
    LoadSettings();

    // --------------------------------------------------------
    // Initialize Direct2D
    // --------------------------------------------------------

    HRESULT hr = InitializeDirect2D();

    if (FAILED(hr))
    {
        MessageBoxW(
            nullptr,
            L"Direct2D / DirectWriteの初期化に失敗しました。",
            APP_NAME,
            MB_OK | MB_ICONERROR);

        return 1;
    }

    // --------------------------------------------------------
    // Register window class
    // --------------------------------------------------------

    WNDCLASSEXW wc = {};

    wc.cbSize = sizeof(wc);

    wc.lpfnWndProc =
        WindowProc;

    wc.hInstance =
        instance;

    wc.lpszClassName =
        L"DesktopClockWindow";

    wc.hCursor =
        LoadCursorW(
            nullptr,
            IDC_ARROW);

    wc.hIcon =
        LoadIconW(
            nullptr,
            IDI_APPLICATION);

    wc.hIconSm =
        LoadIconW(
            nullptr,
            IDI_APPLICATION);

    if (!RegisterClassExW(&wc))
    {
        MessageBoxW(
            nullptr,
            L"ウィンドウクラスの登録に失敗しました。",
            APP_NAME,
            MB_OK | MB_ICONERROR);

        GdiplusShutdown(g_gdiplusToken);

        return 1;
    }

    // --------------------------------------------------------
    // Create transparent clock window
    // --------------------------------------------------------

    g_window = CreateWindowExW(
        WS_EX_LAYERED |
        WS_EX_TOPMOST |
        WS_EX_TOOLWINDOW |
        WS_EX_NOACTIVATE,

        L"DesktopClockWindow",

        APP_NAME,

        WS_POPUP,

        g_settings.x,
        g_settings.y,

        420,
        140,

        nullptr,
        nullptr,

        instance,
        nullptr);

    if (!g_window)
    {
        MessageBoxW(
            nullptr,
            L"時計ウィンドウの作成に失敗しました。",
            APP_NAME,
            MB_OK | MB_ICONERROR);

        GdiplusShutdown(g_gdiplusToken);

        return 1;
    }

    // --------------------------------------------------------
    // Initialize tray icon
    // --------------------------------------------------------

    AddTrayIcon();

    // --------------------------------------------------------
    // Initial rendering
    // --------------------------------------------------------

    RenderClock();

    // Check monitor position
    ValidateWindowPosition();

    // --------------------------------------------------------
    // Start clock timer
    // --------------------------------------------------------

    SetTimer(
        g_window,
        CLOCK_TIMER_ID,
        50,
        nullptr);

    // --------------------------------------------------------
    // Show clock window
    // --------------------------------------------------------

    ShowWindow(
        g_window,
        SW_SHOWNOACTIVATE);

    UpdateWindow(g_window);

    // --------------------------------------------------------
    // Message loop
    // --------------------------------------------------------

    MSG message = {};

    while (GetMessageW(
        &message,
        nullptr,
        0,
        0) > 0)
    {
        TranslateMessage(&message);

        DispatchMessageW(&message);
    }

    // --------------------------------------------------------
    // Final settings save
    // --------------------------------------------------------

    SaveSettings();

    // --------------------------------------------------------
    // GDI+ shutdown
    // --------------------------------------------------------

    GdiplusShutdown(
        g_gdiplusToken);

    return (int)message.wParam;
}

// ============================================================
// End of main.cpp
// ============================================================
