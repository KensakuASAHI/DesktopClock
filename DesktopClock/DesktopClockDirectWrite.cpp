
//#define UNICODE
//#define _UNICODE
#define NOMINMAX

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <cmath>
#include <algorithm>
#include <vector>

#include <shlobj.h>
#include <shobjidl.h>


#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

using REAL = float;
using ARGB = DWORD;

struct Color
{
    BYTE a = 255;
    BYTE r = 255;
    BYTE g = 255;
    BYTE b = 255;

    Color() = default;

    Color(BYTE alpha, BYTE red, BYTE green, BYTE blue)
        : a(alpha), r(red), g(green), b(blue)
    {
    }

    explicit Color(ARGB value)
    {
        a = (BYTE)((value >> 24) & 0xFF);
        r = (BYTE)((value >> 16) & 0xFF);
        g = (BYTE)((value >> 8) & 0xFF);
        b = (BYTE)(value & 0xFF);
    }

    BYTE GetA() const { return a; }
    BYTE GetR() const { return r; }
    BYTE GetG() const { return g; }
    BYTE GetB() const { return b; }

    ARGB GetValue() const
    {
        return ((ARGB)a << 24) |
            ((ARGB)r << 16) |
            ((ARGB)g << 8) |
            (ARGB)b;
    }
};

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
constexpr int CMD_TEXT2_CUSTOM = 2008;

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
constexpr int CMD_AUTOSTART = 2305;

constexpr int CMD_FONT_BOLD = 2310;
constexpr int CMD_FONT_ITALIC = 2311;

constexpr int CMD_SHOW_SECONDS = 2320;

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
    Color textColor = Color(255, 0, 255, 255);
    Color textColor2 = Color(255, 0, 255, 0);
    Color strokeColor = Color(255, 0, 255, 255);

    REAL strokeWidth = 1.5f;

    // Shadow
    REAL shadowOffsetX = 0.0f;
    REAL shadowOffsetY = 2.0f;
    BYTE shadowAlpha = 110;

    // Seconds display
    bool showSeconds = true;

};

struct FontCache
{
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

    // フォント基準位置
    REAL ascent = 0.0f;
    REAL descent = 0.0f;

    bool valid = false;
};

struct BrushCache
{
    ComPtr<ID2D1SolidColorBrush> textBrush;
    ComPtr<ID2D1LinearGradientBrush> gradientBrush;
    ComPtr<ID2D1SolidColorBrush> strokeBrush;
    ComPtr<ID2D1SolidColorBrush> shadowBrush;
    ARGB textColor = 0;
    ARGB textColor2 = 0;
    ARGB strokeColor = 0;
    bool valid = false;
    BYTE shadowAlpha = 0;
};

struct BitmapCache
{
    HBITMAP bitmap = nullptr;
    HBITMAP oldBitmap = nullptr;
    HDC memoryDC = nullptr;
    void* pixels = nullptr;

    // 確保済みビットマップのサイズ
    int width = 0;
    int height = 0;

    bool valid = false;
};


// ============================================================
// Global variables
// ============================================================

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;

// ============================================================
// Tooltip popup
// ============================================================

HWND g_hwndPopup = nullptr;

bool g_trackingMouse = false;
bool g_popupVisible = false;

constexpr UINT POPUP_TIMER_ID = 2;
constexpr UINT POPUP_TRACK_TIMER_ID = 3;

constexpr int POPUP_WIDTH = 170;
constexpr int POPUP_HEIGHT = 38;

constexpr REAL POPUP_RADIUS = 8.0f;
constexpr int POPUP_GAP = 8;

// Popup rendering cache
struct PopupRenderCache
{
    // Direct2D
    ComPtr<ID2D1DCRenderTarget> renderTarget;

    // Brushes
    ComPtr<ID2D1SolidColorBrush> backgroundBrush;
    ComPtr<ID2D1SolidColorBrush> borderBrush;
    ComPtr<ID2D1SolidColorBrush> dateBrush;
    ComPtr<ID2D1SolidColorBrush> weekdayBrush;

    // DirectWrite
    ComPtr<IDWriteTextFormat> dateFormat;
    ComPtr<IDWriteTextFormat> weekdayFormat;

    // DIB
    HDC memoryDC = nullptr;
    HBITMAP bitmap = nullptr;
    HBITMAP oldBitmap = nullptr;
    void* pixels = nullptr;

    int width = 0;
    int height = 0;

    UINT dpi = 96;

    bool valid = false;
};

PopupRenderCache g_popupCache;

REAL g_clockTextTop = 0.0f;
REAL g_clockTextBottom = 0.0f;

bool g_autoStart = false;

ComPtr<ID2D1Factory> g_d2dFactory;
ComPtr<IDWriteFactory> g_dwriteFactory;
ComPtr<ID2D1DCRenderTarget> g_d2dRenderTarget;
ComPtr<ID2D1StrokeStyle> g_strokeStyle;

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

// pt → DIP
REAL PtToDIP(REAL pt)
{
    return pt * (96.0f / 72.0f);
}

// DIP → pixel
REAL DIPToPixel(REAL dip, UINT dpi)
{
    return dip * ((REAL)dpi / 96.0f);
}

// pixel → DIP
REAL PixelToDIP(REAL pixel, UINT dpi)
{
    return pixel * (96.0f / (REAL)dpi);
}

// DIP → pixel (integer)
int DIPToPixelInt(REAL dip, UINT dpi)
{
    return (int)std::ceil(DIPToPixel(dip, dpi));
}

// DIP → pt
REAL DIPToPt(REAL dip)
{
    return dip * (72.0f / 96.0f);
}

// ============================================================
// Release popup resources
// ============================================================

void ReleasePopupResources()
{
    g_popupCache.valid = false;

    // Direct2D must be released before its DC.
    g_popupCache.renderTarget.Reset();

    g_popupCache.backgroundBrush.Reset();
    g_popupCache.borderBrush.Reset();
    g_popupCache.dateBrush.Reset();
    g_popupCache.weekdayBrush.Reset();

    g_popupCache.dateFormat.Reset();
    g_popupCache.weekdayFormat.Reset();

    if (g_popupCache.memoryDC)
    {
        if (g_popupCache.oldBitmap)
        {
            SelectObject(
                g_popupCache.memoryDC,
                g_popupCache.oldBitmap);
        }

        if (g_popupCache.bitmap)
        {
            DeleteObject(g_popupCache.bitmap);
        }

        DeleteDC(g_popupCache.memoryDC);
    }

    g_popupCache = PopupRenderCache();
}

// ============================================================
// Initialize popup resources
// ============================================================

HRESULT InitializePopupResources(
    HDC screenDC,
    UINT dpi)
{
    if (!screenDC)
        return E_INVALIDARG;

    if (g_popupCache.valid &&
        g_popupCache.dpi == dpi)
    {
        return S_OK;
    }

    ReleasePopupResources();

    HRESULT hr;

    // --------------------------------------------------------
    // Memory DC
    // --------------------------------------------------------

    g_popupCache.memoryDC =
        CreateCompatibleDC(screenDC);

    if (!g_popupCache.memoryDC)
        return HRESULT_FROM_WIN32(GetLastError());

    // --------------------------------------------------------
    // Direct2D render target
    // --------------------------------------------------------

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
        g_popupCache.renderTarget.GetAddressOf());

    if (FAILED(hr))
    {
        ReleasePopupResources();
        return hr;
    }

    g_popupCache.renderTarget->SetDpi(
        (FLOAT)dpi,
        (FLOAT)dpi);

    // --------------------------------------------------------
    // Background brush
    // --------------------------------------------------------

    hr = g_popupCache.renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.10f,
            0.12f,
            0.16f,
            0.94f),
        g_popupCache.backgroundBrush.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    // --------------------------------------------------------
    // Border brush
    // --------------------------------------------------------

    hr = g_popupCache.renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.45f,
            0.52f,
            0.63f,
            0.75f),
        g_popupCache.borderBrush.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    // --------------------------------------------------------
    // Date brush
    // --------------------------------------------------------

    hr = g_popupCache.renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.82f,
            0.86f,
            0.92f,
            1.0f),
        g_popupCache.dateBrush.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    // --------------------------------------------------------
    // Weekday brush
    // --------------------------------------------------------

    hr = g_popupCache.renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.82f,
            0.86f,
            0.92f,
            1.0f),
        g_popupCache.weekdayBrush.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    // --------------------------------------------------------
    // Date format
    // --------------------------------------------------------

    hr = g_dwriteFactory->CreateTextFormat(
        L"Segoe UI",
        nullptr,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        14.0f,
        L"ja-JP",
        g_popupCache.dateFormat.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    g_popupCache.dateFormat->SetTextAlignment(
        DWRITE_TEXT_ALIGNMENT_LEADING);

    g_popupCache.dateFormat->SetParagraphAlignment(
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // --------------------------------------------------------
    // Weekday format
    // --------------------------------------------------------

    hr = g_dwriteFactory->CreateTextFormat(
        L"Segoe UI",
        nullptr,
        DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        14.0f,
        L"ja-JP",
        g_popupCache.weekdayFormat.GetAddressOf());

    if (FAILED(hr))
        goto Error;

    g_popupCache.weekdayFormat->SetTextAlignment(
        DWRITE_TEXT_ALIGNMENT_TRAILING);

    g_popupCache.weekdayFormat->SetParagraphAlignment(
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // --------------------------------------------------------
    // Save
    // --------------------------------------------------------

    g_popupCache.dpi = dpi;
    g_popupCache.valid = true;

    return S_OK;

Error:

    ReleasePopupResources();

    return hr;
}

// ============================================================
// Update popup bitmap
// ============================================================

HRESULT UpdatePopupBitmap(
    int width,
    int height,
    HDC screenDC)
{
    if (width <= 0 ||
        height <= 0 ||
        !screenDC ||
        !g_popupCache.memoryDC)
    {
        return E_INVALIDARG;
    }

    if (g_popupCache.bitmap &&
        g_popupCache.width == width &&
        g_popupCache.height == height)
    {
        return S_OK;
    }

    // --------------------------------------------------------
    // Release previous bitmap
    // --------------------------------------------------------

    if (g_popupCache.bitmap)
    {
        if (g_popupCache.oldBitmap)
        {
            SelectObject(
                g_popupCache.memoryDC,
                g_popupCache.oldBitmap);

            g_popupCache.oldBitmap = nullptr;
        }

        DeleteObject(g_popupCache.bitmap);

        g_popupCache.bitmap = nullptr;
        g_popupCache.pixels = nullptr;
    }

    // --------------------------------------------------------
    // Create DIB
    // --------------------------------------------------------

    BITMAPINFO bmi = {};

    bmi.bmiHeader.biSize =
        sizeof(BITMAPINFOHEADER);

    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;

    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    g_popupCache.bitmap = CreateDIBSection(
        screenDC,
        &bmi,
        DIB_RGB_COLORS,
        &g_popupCache.pixels,
        nullptr,
        0);

    if (!g_popupCache.bitmap ||
        !g_popupCache.pixels)
    {
        if (g_popupCache.bitmap)
            DeleteObject(g_popupCache.bitmap);

        g_popupCache.bitmap = nullptr;
        g_popupCache.pixels = nullptr;

        return E_FAIL;
    }

    // --------------------------------------------------------
    // Select bitmap
    // --------------------------------------------------------

    HGDIOBJ oldObject = SelectObject(
        g_popupCache.memoryDC,
        g_popupCache.bitmap);

    if (!oldObject || oldObject == HGDI_ERROR)
    {
        DeleteObject(g_popupCache.bitmap);

        g_popupCache.bitmap = nullptr;
        g_popupCache.pixels = nullptr;

        return E_FAIL;
    }

    g_popupCache.oldBitmap =
        (HBITMAP)oldObject;

    g_popupCache.width = width;
    g_popupCache.height = height;

    return S_OK;
}

// ============================================================
// Update popup position
// ============================================================


void UpdatePopupPosition()
{
    if (!g_hwndPopup || !g_window)
        return;

    if (g_popupCache.width <= 0 ||
        g_popupCache.height <= 0)
        return;

    RECT clockRect = {};

    if (!GetWindowRect(g_window, &clockRect))
        return;

    HMONITOR monitor = MonitorFromWindow(
        g_window,
        MONITOR_DEFAULTTONEAREST);

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);

    if (!GetMonitorInfoW(monitor, &mi))
        return;

    const RECT& work = mi.rcWork;

    const int width = g_popupCache.width;
    const int height = g_popupCache.height;

    // Horizontal center alignment
    const int clockCenterX =
        clockRect.left +
        (clockRect.right - clockRect.left) / 2;

    int x = clockCenterX - width / 2;

    // ポップアップの位置を時計文字の上下端を基準にする
    int gap = MulDiv(
        POPUP_GAP,
        g_popupCache.dpi,
        96);

    // 時計文字の下側
    int textBottom = clockRect.top +
        MulDiv(
            (int)std::ceil(g_clockTextBottom),
            g_popupCache.dpi,
            96);

    int y = textBottom + gap;

    // 下側に収まらなければ上側へ
    if (y + height > work.bottom)
    {
        int textTop = clockRect.top +
            MulDiv(
                (int)std::floor(g_clockTextTop),
                g_popupCache.dpi,
                96);

        y = textTop - height - gap;
    }

    // Display above if insufficient space
    if (y + height > work.bottom)
    {
        y = clockRect.top - height - gap;
    }

    // Clamp to monitor work area
    int minX = static_cast<int>(work.left);

    int maxX = std::max(
        minX,
        static_cast<int>(work.right) - width);

    int minY = static_cast<int>(work.top);

    int maxY = std::max(
        minY,
        static_cast<int>(work.bottom) - height);

    x = std::clamp(x, minX, maxX);
    y = std::clamp(y, minY, maxY);

    // Skip unnecessary window positioning
    RECT currentRect = {};

    if (GetWindowRect(g_hwndPopup, &currentRect))
    {
        if (currentRect.left == x &&
            currentRect.top == y &&
            currentRect.right - currentRect.left == width &&
            currentRect.bottom - currentRect.top == height)
        {
            return;
        }
    }

    SetWindowPos(
        g_hwndPopup,
        HWND_TOPMOST,
        x,
        y,
        width,
        height,
        SWP_NOACTIVATE |
        SWP_NOREDRAW);
}


// ============================================================
// Render popup
// ============================================================


HRESULT RenderPopup()
{
    if (!g_hwndPopup ||
        !g_d2dFactory ||
        !g_dwriteFactory)
    {
        return E_FAIL;
    }

    // --------------------------------------------------------
    // Initialize local variables
    // --------------------------------------------------------

    HRESULT hr = S_OK;

    HDC screenDC = nullptr;

    UINT dpi = 96;

    int width = 0;
    int height = 0;

    RECT rc = {};
    RECT popupRect = {};

    SYSTEMTIME st = {};

    const wchar_t* weekdays[] =
    {
        L"日曜日",
        L"月曜日",
        L"火曜日",
        L"水曜日",
        L"木曜日",
        L"金曜日",
        L"土曜日"
    };

    wchar_t dateBuffer[64] = {};
    
    D2D1_ROUNDED_RECT roundedRect = {};

    ID2D1DCRenderTarget* target = nullptr;

    POINT destination = {};
    POINT source = {};

    SIZE size = {};

    BLENDFUNCTION blend = {};

    // --------------------------------------------------------
    // Get DPI
    // --------------------------------------------------------

    dpi = GetDpiForWindow(g_window);

    if (dpi == 0)
        dpi = 96;

    // --------------------------------------------------------
    // Screen DC
    // --------------------------------------------------------

    screenDC = GetDC(nullptr);

    if (!screenDC)
        return HRESULT_FROM_WIN32(GetLastError());

    // --------------------------------------------------------
    // Initialize resources
    // --------------------------------------------------------

    hr = InitializePopupResources(
        screenDC,
        dpi);

    if (FAILED(hr))
        goto Cleanup;

    // --------------------------------------------------------
    // Calculate bitmap size
    // --------------------------------------------------------

    width = MulDiv(
        POPUP_WIDTH,
        dpi,
        96);

    height = MulDiv(
        POPUP_HEIGHT,
        dpi,
        96);

    // --------------------------------------------------------
    // Update bitmap
    // --------------------------------------------------------

    hr = UpdatePopupBitmap(
        width,
        height,
        screenDC);

    if (FAILED(hr))
        goto Cleanup;

    // --------------------------------------------------------
    // Bind Direct2D target
    // --------------------------------------------------------

    rc = {
        0,
        0,
        width,
        height
    };


    hr = g_popupCache.renderTarget->BindDC(
        g_popupCache.memoryDC,
        &rc);

    if (FAILED(hr))
        goto Cleanup;

    g_popupCache.renderTarget->SetDpi(
        (FLOAT)dpi,
        (FLOAT)dpi);

    // --------------------------------------------------------
    // Current date and time
    // --------------------------------------------------------

    GetLocalTime(&st);

    swprintf_s(
        dateBuffer,
        L"%04d年%02d月%02d日",
        st.wYear,
        st.wMonth,
        st.wDay);

    // --------------------------------------------------------
    // Begin drawing
    // --------------------------------------------------------

    target = g_popupCache.renderTarget.Get();

    target->BeginDraw();

    target->SetAntialiasMode(
        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    target->SetTextAntialiasMode(
        D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    // Transparent background
    target->Clear(
        D2D1::ColorF(0, 0, 0, 0));

    // --------------------------------------------------------
    // Background
    // --------------------------------------------------------

    roundedRect =
        D2D1::RoundedRect(
            D2D1::RectF(
                0.5f,
                0.5f,
                (REAL)POPUP_WIDTH - 0.5f,
                (REAL)POPUP_HEIGHT - 0.5f),
            POPUP_RADIUS,
            POPUP_RADIUS);

    target->FillRoundedRectangle(
        roundedRect,
        g_popupCache.backgroundBrush.Get());

    // --------------------------------------------------------
    // Border
    // --------------------------------------------------------

    target->DrawRoundedRectangle(
        roundedRect,
        g_popupCache.borderBrush.Get(),
        1.0f);

    // --------------------------------------------------------
    // Date
    // --------------------------------------------------------

    target->DrawText(
        dateBuffer,
        (UINT32)wcslen(dateBuffer),
        g_popupCache.dateFormat.Get(),
        D2D1::RectF(
            8.0f,
            4.0f,
            116.0f,
            34.0f),
        g_popupCache.dateBrush.Get());

    // --------------------------------------------------------
    // Weekday
    // --------------------------------------------------------

    target->DrawText(
        weekdays[st.wDayOfWeek],
        (UINT32)wcslen(weekdays[st.wDayOfWeek]),
        g_popupCache.weekdayFormat.Get(),
        D2D1::RectF(
            110.0f,
            4.0f,
            162.0f,
            34.0f),
        g_popupCache.weekdayBrush.Get());

    // --------------------------------------------------------
    // End drawing
    // --------------------------------------------------------

    hr = target->EndDraw();

    if (hr == D2DERR_RECREATE_TARGET)
    {
        ReleasePopupResources();
        goto Cleanup;
    }

    if (FAILED(hr))
        goto Cleanup;

    // --------------------------------------------------------
    // Position
    // --------------------------------------------------------

    UpdatePopupPosition();

    // --------------------------------------------------------
    // Update layered window
    // --------------------------------------------------------

    GetWindowRect(
        g_hwndPopup,
        &popupRect);

    destination = {
        popupRect.left,
        popupRect.top
    };

    source = {
        0,
        0
    };

    size = {
        width,
        height
    };

    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    if (!UpdateLayeredWindow(
        g_hwndPopup,
        screenDC,
        &destination,
        &size,
        g_popupCache.memoryDC,
        &source,
        0,
        &blend,
        ULW_ALPHA))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }

Cleanup:

    ReleaseDC(nullptr, screenDC);

    return hr;
}


// ============================================================
// Create popup window
// ============================================================

void CreatePopupWindow()
{
    WNDCLASSEXW wc = {};

    wc.cbSize = sizeof(wc);

    wc.lpfnWndProc = DefWindowProcW;

    wc.hInstance = g_instance;

    wc.lpszClassName =
        L"DesktopClockPopup";

    if (!RegisterClassExW(&wc) &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        return;
    }

    g_hwndPopup = CreateWindowExW(
        WS_EX_TOPMOST |
        WS_EX_TOOLWINDOW |
        WS_EX_NOACTIVATE |
        WS_EX_LAYERED |
        WS_EX_TRANSPARENT,

        L"DesktopClockPopup",

        L"",

        WS_POPUP,

        0,
        0,
        POPUP_WIDTH,
        POPUP_HEIGHT,

        nullptr,
        nullptr,
        g_instance,
        nullptr);
}

// ============================================================
// Show popup
// ============================================================

void ShowPopup()
{
    if (!g_hwndPopup || g_dragging)
        return;

    // Already visible
    if (g_popupVisible)
        return;

    // Render before showing
    if (FAILED(RenderPopup()))
        return;

    ShowWindow(
        g_hwndPopup,
        SW_SHOWNOACTIVATE);

    g_popupVisible = true;

    // Update date/time every second
    SetTimer(
        g_window,
        POPUP_TIMER_ID,
        1000,
        nullptr);

    // Monitor cursor position
    SetTimer(
        g_window,
        POPUP_TRACK_TIMER_ID,
        100,
        nullptr);
}

// ============================================================
// Hide popup
// ============================================================

void HidePopup()
{
    if (g_hwndPopup)
    {
        ShowWindow(
            g_hwndPopup,
            SW_HIDE);
    }

    KillTimer(
        g_window,
        POPUP_TIMER_ID);

    KillTimer(
        g_window,
        POPUP_TRACK_TIMER_ID);

    g_popupVisible = false;
}

// ============================================================
// Check mouse position
// ============================================================

bool IsCursorWithinPopupArea()
{
    POINT point = {};

    if (!GetCursorPos(&point))
        return false;

    // --------------------------------------------------------
    // Clock window
    // --------------------------------------------------------

    RECT clockRect = {};

    if (GetWindowRect(
        g_window,
        &clockRect))
    {
        if (PtInRect(&clockRect, point))
            return true;
    }

    // --------------------------------------------------------
    // Popup window
    // --------------------------------------------------------

    if (g_popupVisible && g_hwndPopup)
    {
        RECT popupRect = {};

        if (GetWindowRect(
            g_hwndPopup,
            &popupRect))
        {
            if (PtInRect(&popupRect, point))
                return true;
        }
    }

    return false;
}

D2D1_COLOR_F ToD2DColor(const Color& color)
{
    return D2D1::ColorF(
        color.GetR() / 255.0f,
        color.GetG() / 255.0f,
        color.GetB() / 255.0f,
        color.GetA() / 255.0f);
}

REAL ClampStrokeWidth(REAL value)
{
    if (!std::isfinite(value))
        return 3.0f;

    return std::clamp(
        value,
        0.0f,
        15.0f);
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

    if (SUCCEEDED(hr))
    {
        D2D1_STROKE_STYLE_PROPERTIES strokeProperties =
            D2D1::StrokeStyleProperties(
                D2D1_CAP_STYLE_ROUND,   // startCap
                D2D1_CAP_STYLE_ROUND,   // endCap
                D2D1_CAP_STYLE_ROUND,   // dashCap
                D2D1_LINE_JOIN_ROUND,   // lineJoin
                10.0f,                  // miterLimit
                D2D1_DASH_STYLE_SOLID,  // dashStyle
                0.0f);                  // dashOffset

        hr = g_d2dFactory->CreateStrokeStyle(
            &strokeProperties,
            nullptr,
            0,
            g_strokeStyle.GetAddressOf());
    }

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
    ComPtr<IDWriteFontCollection> collection;
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteFont> font;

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

    hr = collection->GetFontFamily(
        familyIndex,
        family.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = family->GetFirstMatchingFont(
        GetDWriteWeight(),
        DWRITE_FONT_STRETCH_NORMAL,
        g_settings.italic
        ? DWRITE_FONT_STYLE_ITALIC
        : DWRITE_FONT_STYLE_NORMAL,
        font.GetAddressOf());

    if (FAILED(hr))
        return hr;

    hr = font->CreateFontFace(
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
    // --------------------------------------------------------
    // Check cache
    // --------------------------------------------------------

    if (g_geometryCache.valid &&
        g_geometryCache.text == text &&
        g_geometryCache.strokeWidth == g_settings.strokeWidth)
    {
        return S_OK;
    }

    // --------------------------------------------------------
    // Release old geometry
    // --------------------------------------------------------

    g_geometryCache = GeometryCache();

    if (!g_fontCache.valid)
        return E_FAIL;

    UINT32 count = (UINT32)text.size();

    if (count == 0)
        return E_INVALIDARG;

    // --------------------------------------------------------
    // Allocate glyph buffers
    // --------------------------------------------------------

    std::vector<UINT32> codePoints(count);
    std::vector<UINT16> glyphIndices(count);
    std::vector<DWRITE_GLYPH_METRICS> metrics(count);
    std::vector<FLOAT> advances(count);
    std::vector<DWRITE_GLYPH_OFFSET> offsets(count);

    for (UINT32 i = 0; i < count; ++i)
        codePoints[i] = (UINT32)text[i];

    // --------------------------------------------------------
    // Get glyph indices
    // --------------------------------------------------------

    HRESULT hr =
        g_fontCache.fontFace->GetGlyphIndices(
            codePoints.data(),
            count,
            glyphIndices.data());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Get glyph metrics
    // --------------------------------------------------------

    hr = g_fontCache.fontFace->GetDesignGlyphMetrics(
        glyphIndices.data(),
        count,
        metrics.data(),
        FALSE);

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Font metrics
    // --------------------------------------------------------

    DWRITE_FONT_METRICS fontMetrics = {};

    g_fontCache.fontFace->GetMetrics(&fontMetrics);

    if (fontMetrics.designUnitsPerEm == 0)
        return E_FAIL;

    // pt → DIP
    REAL fontSizeDIP = PtToDIP(g_settings.fontSize);

    FLOAT scale =
        fontSizeDIP /
        fontMetrics.designUnitsPerEm;

    // フォントの垂直メトリクス
    g_geometryCache.ascent =
        fontMetrics.ascent * scale;

    g_geometryCache.descent =
        fontMetrics.descent * scale;

    // --------------------------------------------------------
    // Glyph advances
    // --------------------------------------------------------

    for (UINT32 i = 0; i < count; ++i)
    {
        advances[i] =
            metrics[i].advanceWidth * scale;

        offsets[i].advanceOffset = 0.0f;
        offsets[i].ascenderOffset = 0.0f;
    }

    // --------------------------------------------------------
    // Create geometry
    // --------------------------------------------------------

    hr = g_d2dFactory->CreatePathGeometry(
        g_geometryCache.geometry.GetAddressOf());

    if (FAILED(hr))
        return hr;

    ComPtr<ID2D1GeometrySink> sink;

    hr = g_geometryCache.geometry->Open(
        sink.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Generate glyph outlines
    // --------------------------------------------------------

    hr = g_fontCache.fontFace->GetGlyphRunOutline(
        fontSizeDIP,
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
    // Calculate bounds
    // --------------------------------------------------------

    hr = g_geometryCache.geometry->GetBounds(
        nullptr,
        &g_geometryCache.bounds);

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Save cache information
    // --------------------------------------------------------

    g_geometryCache.text = text;

    g_geometryCache.strokeWidth =
        g_settings.strokeWidth;

    g_geometryCache.valid = true;

    return S_OK;
}

REAL GetMaximumClockTextWidth()
{
    if (!g_fontCache.valid)
        return 0.0f;

    DWRITE_FONT_METRICS fontMetrics = {};

    g_fontCache.fontFace->GetMetrics(&fontMetrics);

    if (fontMetrics.designUnitsPerEm == 0)
        return 0.0f;

    // --------------------------------------------------------
    // Get glyph indices
    // --------------------------------------------------------

    UINT32 digits[10] =
    {
        L'0', L'1', L'2', L'3', L'4',
        L'5', L'6', L'7', L'8', L'9'
    };

    UINT16 digitGlyphs[10] = {};

    HRESULT hr = g_fontCache.fontFace->GetGlyphIndices(
        digits,
        10,
        digitGlyphs);

    if (FAILED(hr))
        return 0.0f;

    DWRITE_GLYPH_METRICS digitMetrics[10] = {};

    hr = g_fontCache.fontFace->GetDesignGlyphMetrics(
        digitGlyphs,
        10,
        digitMetrics,
        FALSE);

    if (FAILED(hr))
        return 0.0f;

    // --------------------------------------------------------
    // Maximum digit advance
    // --------------------------------------------------------

    FLOAT maxDigitWidth = 0.0f;

    for (int i = 0; i < 10; ++i)
    {
        maxDigitWidth = std::max(
            maxDigitWidth,
            (FLOAT)digitMetrics[i].advanceWidth);
    }

    // --------------------------------------------------------
    // Colon advance
    // --------------------------------------------------------

    UINT32 colon = L':';
    UINT16 colonGlyph = 0;

    hr = g_fontCache.fontFace->GetGlyphIndices(
        &colon,
        1,
        &colonGlyph);

    if (FAILED(hr))
        return 0.0f;

    DWRITE_GLYPH_METRICS colonMetrics = {};

    hr = g_fontCache.fontFace->GetDesignGlyphMetrics(
        &colonGlyph,
        1,
        &colonMetrics,
        FALSE);

    if (FAILED(hr))
        return 0.0f;

    // --------------------------------------------------------
    // Clock width
    // --------------------------------------------------------

    FLOAT maxWidth;

    if (g_settings.showSeconds)
    {
        // HH:MM:SS
        // 6 digits + 2 colons

        maxWidth =
            maxDigitWidth * 6.0f +
            colonMetrics.advanceWidth * 2.0f;
    }
    else
    {
        // HH:MM
        // 4 digits + 1 colon

        maxWidth =
            maxDigitWidth * 4.0f +
            colonMetrics.advanceWidth;
    }

    // pt → DIP
    REAL fontSizeDIP = PtToDIP(g_settings.fontSize);

    return maxWidth *
        fontSizeDIP /
        fontMetrics.designUnitsPerEm;
}

HRESULT UpdateBrushCache()
{
    if (!g_d2dRenderTarget)
        return E_FAIL;

    ARGB textColor =
        g_settings.textColor.GetValue();

    ARGB textColor2 =
        g_settings.textColor2.GetValue();

    ARGB strokeColor =
        g_settings.strokeColor.GetValue();

    // --------------------------------------------------------
    // Check cache
    // --------------------------------------------------------

    if (g_brushCache.valid &&
        g_brushCache.textColor == textColor &&
        g_brushCache.textColor2 == textColor2 &&
        g_brushCache.strokeColor == strokeColor &&
        g_brushCache.textBrush &&
        g_brushCache.strokeBrush &&
        g_brushCache.shadowBrush &&
        g_brushCache.gradientBrush &&
        g_brushCache.shadowAlpha == g_settings.shadowAlpha)
    {
        return S_OK;
    }

    g_brushCache = BrushCache();

    HRESULT hr;

    // --------------------------------------------------------
    // Text brush
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->CreateSolidColorBrush(
        ToD2DColor(g_settings.textColor),
        g_brushCache.textBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;


    // --------------------------------------------------------
    // Gradient stops
    // --------------------------------------------------------
    D2D1_GRADIENT_STOP stops[3] = {};

    stops[0].position = 0.0f;
    stops[0].color =
        ToD2DColor(g_settings.textColor);

    stops[1].position = 0.5f;
    stops[1].color =
        ToD2DColor(g_settings.textColor2);

    stops[2].position = 1.0f;
    stops[2].color =
        ToD2DColor(g_settings.textColor);

    // --------------------------------------------------------
    // Create gradient stop collection
    // --------------------------------------------------------

    ComPtr<ID2D1GradientStopCollection> stopCollection;

    hr = g_d2dRenderTarget->CreateGradientStopCollection(
        stops,
        3,
        D2D1_GAMMA_2_2,
        D2D1_EXTEND_MODE_CLAMP,
        stopCollection.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Create gradient brush
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->CreateLinearGradientBrush(
        D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(0.0f, 0.0f),
            D2D1::Point2F(100.0f, 0.0f)),
        stopCollection.Get(),
        g_brushCache.gradientBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Stroke brush
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->CreateSolidColorBrush(
        ToD2DColor(g_settings.strokeColor),
        g_brushCache.strokeBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Shadow brush
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.0f,
            0.0f,
            0.0f,
            g_settings.shadowAlpha / 255.0f),
        g_brushCache.shadowBrush.GetAddressOf());

    if (FAILED(hr))
        return hr;

    // --------------------------------------------------------
    // Save cache information
    // --------------------------------------------------------

    g_brushCache.textColor = textColor;
    g_brushCache.textColor2 = textColor2;
    g_brushCache.strokeColor = strokeColor;

    g_brushCache.shadowAlpha = g_settings.shadowAlpha;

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
    // --------------------------------------------------------
    // Validate parameters
    // --------------------------------------------------------

    if (!screenDC || width <= 0 || height <= 0)
        return E_INVALIDARG;

    // --------------------------------------------------------
    // Reuse existing bitmap
    // --------------------------------------------------------

    if (g_bitmapCache.valid &&
        g_bitmapCache.bitmap &&
        g_bitmapCache.memoryDC &&
        g_bitmapCache.pixels &&
        g_bitmapCache.width >= width &&
        g_bitmapCache.height >= height)
    {
        return S_OK;
    }

    // --------------------------------------------------------
    // Release old bitmap
    // --------------------------------------------------------

    ReleaseBitmapCache();

    // --------------------------------------------------------
    // Create memory DC
    // --------------------------------------------------------

    g_bitmapCache.memoryDC =
        CreateCompatibleDC(screenDC);

    if (!g_bitmapCache.memoryDC)
        return HRESULT_FROM_WIN32(GetLastError());

    // --------------------------------------------------------
    // Allocate bitmap with some extra capacity
    // --------------------------------------------------------

    constexpr int EXTRA_WIDTH = 16;
    constexpr int EXTRA_HEIGHT = 8;

    int bitmapWidth = width + EXTRA_WIDTH;
    int bitmapHeight = height + EXTRA_HEIGHT;

    // --------------------------------------------------------
    // Create DIB section
    // --------------------------------------------------------

    BITMAPINFO bitmapInfo = {};

    bitmapInfo.bmiHeader.biSize =
        sizeof(BITMAPINFOHEADER);

    bitmapInfo.bmiHeader.biWidth =
        bitmapWidth;

    bitmapInfo.bmiHeader.biHeight =
        -bitmapHeight;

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

    // --------------------------------------------------------
    // Select bitmap
    // --------------------------------------------------------

    HGDIOBJ oldObject = SelectObject(
        g_bitmapCache.memoryDC,
        g_bitmapCache.bitmap);

    if (!oldObject || oldObject == HGDI_ERROR)
    {
        ReleaseBitmapCache();
        return E_FAIL;
    }

    g_bitmapCache.oldBitmap =
        (HBITMAP)oldObject;

    // --------------------------------------------------------
    // Save cache information
    // --------------------------------------------------------

    g_bitmapCache.width = bitmapWidth;
    g_bitmapCache.height = bitmapHeight;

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

    g_strokeStyle.Reset();

    // Direct2D
    g_d2dRenderTarget.Reset();

    // Factories
    g_dwriteFactory.Reset();

    g_d2dFactory.Reset();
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


std::wstring GetStartupShortcutPath()
{
    PWSTR path = nullptr;

    HRESULT hr = SHGetKnownFolderPath(
        FOLDERID_Startup,
        0,
        nullptr,
        &path);

    if (FAILED(hr))
        return L"";

    std::wstring result(path);

    CoTaskMemFree(path);

    return result + L"\\DesktopClock.lnk";
}

bool SetAutoStart(bool enable)
{
    std::wstring shortcutPath =
        GetStartupShortcutPath();

    if (shortcutPath.empty())
        return false;

    if (!enable)
    {
        if (DeleteFileW(shortcutPath.c_str()))
            return true;

        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }

    HRESULT hr = CoInitializeEx(
        nullptr,
        COINIT_APARTMENTTHREADED);

    bool uninitialize = SUCCEEDED(hr);

    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
        return false;

    ComPtr<IShellLinkW> shellLink;

    hr = CoCreateInstance(
        CLSID_ShellLink,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(shellLink.GetAddressOf()));

    if (FAILED(hr))
    {
        if (uninitialize)
            CoUninitialize();

        return false;
    }

    wchar_t exePath[MAX_PATH] = {};

    GetModuleFileNameW(
        nullptr,
        exePath,
        MAX_PATH);

    shellLink->SetPath(exePath);
    shellLink->SetWorkingDirectory(
        exePath);

    ComPtr<IPersistFile> persistFile;

    hr = shellLink.As(&persistFile);

    if (SUCCEEDED(hr))
    {
        hr = persistFile->Save(
            shortcutPath.c_str(),
            TRUE);
    }

    if (uninitialize)
        CoUninitialize();

    return SUCCEEDED(hr);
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

    swprintf_s(buffer, L"%08X", g_settings.textColor2.GetValue());
    WritePrivateProfileStringW(
        L"Style", L"TextColor2", buffer, g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%08X",
        g_settings.strokeColor.GetValue());

    WritePrivateProfileStringW(
        L"Style",
        L"StrokeColor",
        buffer,
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%.2f",
        g_settings.shadowOffsetX);

    WritePrivateProfileStringW(
        L"Shadow",
        L"OffsetX",
        buffer,
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%.2f",
        g_settings.shadowOffsetY);

    WritePrivateProfileStringW(
        L"Shadow",
        L"OffsetY",
        buffer,
        g_iniPath.c_str());

    swprintf_s(
        buffer,
        L"%d",
        g_settings.shadowAlpha);

    WritePrivateProfileStringW(
        L"Shadow",
        L"Alpha",
        buffer,
        g_iniPath.c_str());

    WritePrivateProfileStringW(
        L"General",
        L"AutoStart",
        g_autoStart ? L"1" : L"0",
        g_iniPath.c_str());

    WritePrivateProfileStringW(
        L"General",
        L"ShowSeconds",
        g_settings.showSeconds ? L"1" : L"0",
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

    if (g_settings.fontName.empty())
    {
        g_settings.fontName = L"Segoe UI";
    }

    // Font size
    GetPrivateProfileStringW(
        L"Font",
        L"Size",
        L"64",
        buffer,
        256,
        g_iniPath.c_str());

    REAL loadedFontSize = (REAL)_wtof(buffer);

    if (!std::isfinite(loadedFontSize) ||
        loadedFontSize < 6.0f ||
        loadedFontSize > 300.0f)
    {
        loadedFontSize = 64.0f;
    }

    g_settings.fontSize = loadedFontSize;

    // Font weight
    g_settings.fontWeight =
        GetPrivateProfileIntW(
            L"Font",
            L"Weight",
            FW_NORMAL,
            g_iniPath.c_str());

    if (g_settings.fontWeight < 100 ||
        g_settings.fontWeight > 900)
    {
        g_settings.fontWeight = FW_NORMAL;
    }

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
        ClampStrokeWidth((REAL)_wtof(buffer));


    const Settings defaults;

    auto loadColor = [&buffer](const wchar_t* key, Color& color,
                               const Color& defaultColor)
    {
        wchar_t defaultValue[9] = {};
        swprintf_s(
            defaultValue,
            L"%08X",
            static_cast<unsigned int>(defaultColor.GetValue()));

        GetPrivateProfileStringW(
            L"Style",
            key,
            defaultValue,
            buffer,
            256,
            g_iniPath.c_str());

        color = Color((ARGB)wcstoul(buffer, nullptr, 16));
    };

    loadColor(L"TextColor",  g_settings.textColor,  defaults.textColor);
    loadColor(L"TextColor2", g_settings.textColor2, defaults.textColor2);
    loadColor(L"StrokeColor", g_settings.strokeColor, defaults.strokeColor);

    GetPrivateProfileStringW(
        L"Shadow",
        L"OffsetX",
        L"0",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.shadowOffsetX =
        std::clamp((REAL)_wtof(buffer), -20.0f, 20.0f);

    GetPrivateProfileStringW(
        L"Shadow",
        L"OffsetY",
        L"2",
        buffer,
        256,
        g_iniPath.c_str());

    g_settings.shadowOffsetY =
        std::clamp((REAL)_wtof(buffer), -20.0f, 20.0f);

    int shadowAlpha = GetPrivateProfileIntW(
        L"Shadow",
        L"Alpha",
        110,
        g_iniPath.c_str());

    g_settings.shadowAlpha =
        static_cast<BYTE>(
            std::clamp(shadowAlpha, 0, 255));

    g_settings.showSeconds =
        GetPrivateProfileIntW(
            L"General",
            L"ShowSeconds",
            1,
            g_iniPath.c_str()) != 0;

    g_autoStart =
        GetPrivateProfileIntW(
            L"General",
            L"AutoStart",
            0,
            g_iniPath.c_str()) != 0;

    std::wstring shortcutPath =
        GetStartupShortcutPath();

    g_autoStart =
        !shortcutPath.empty() &&
        GetFileAttributesW(shortcutPath.c_str())
        != INVALID_FILE_ATTRIBUTES;
}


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

    wchar_t buffer[32] = {};

    if (g_settings.showSeconds)
    {
        swprintf_s(
            buffer,
            L"%02d:%02d:%02d",
            time.wHour,
            time.wMinute,
            time.wSecond);
    }
    else
    {
        swprintf_s(
            buffer,
            L"%02d:%02d",
            time.wHour,
            time.wMinute);
    }

    return buffer;
}

// ============================================================
// Clock rendering
// ============================================================

HRESULT RecreateRenderTarget()
{
    // --------------------------------------------------------
    // Validate factory
    // --------------------------------------------------------

    if (!g_d2dFactory)
        return E_FAIL;

    // --------------------------------------------------------
    // Release target-dependent resources
    // --------------------------------------------------------

    g_brushCache = BrushCache();

    // --------------------------------------------------------
    // Release old target
    // --------------------------------------------------------

    g_d2dRenderTarget.Reset();

    // --------------------------------------------------------
    // Create new target
    // --------------------------------------------------------

    D2D1_RENDER_TARGET_PROPERTIES properties =
        D2D1::RenderTargetProperties();

    properties.pixelFormat.format =
        DXGI_FORMAT_B8G8R8A8_UNORM;

    properties.pixelFormat.alphaMode =
        D2D1_ALPHA_MODE_PREMULTIPLIED;

    properties.usage =
        D2D1_RENDER_TARGET_USAGE_NONE;

    HRESULT hr = g_d2dFactory->CreateDCRenderTarget(
        &properties,
        g_d2dRenderTarget.GetAddressOf());

    return hr;
}


void RenderClock()
{
    if (!g_window ||
        !g_d2dRenderTarget ||
        !g_d2dFactory ||
        !g_dwriteFactory)
        return;

    g_settings.strokeWidth =
        ClampStrokeWidth(g_settings.strokeWidth);

    std::wstring time = GetCurrentTimeString();

    // 現在のウィンドウのDPIを取得
    UINT dpi = GetDpiForWindow(g_window);

    if (dpi == 0)
        dpi = 96;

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

    // 輪郭線の太さ：pt → DIP
    REAL strokeWidthDIP =
        PtToDIP(g_settings.strokeWidth);

    // 余白：DIP
    REAL margin =
        strokeWidthDIP * 2.0f + 12.0f;

    REAL textWidth =
        bounds.right - bounds.left;

    // --------------------------------------------------------
    // Fixed clock width and height
    // --------------------------------------------------------

    REAL maxTextWidth =
        GetMaximumClockTextWidth();

    REAL textHeight =
        g_geometryCache.ascent +
        g_geometryCache.descent;

    // 時計の幅：DIP
    REAL widthDIP =
        maxTextWidth + margin * 2.0f + 8.0f;

    // 時計の高さ：DIP
    REAL heightDIP =
        textHeight + margin * 2.0f + 8.0f;

    // 最小サイズ：DIP
    widthDIP = std::max(widthDIP, 100.0f);
    heightDIP = std::max(heightDIP, 50.0f);

    // DIP → pixel
    int width =
        DIPToPixelInt(widthDIP, dpi);

    int height =
        DIPToPixelInt(heightDIP, dpi);

    width = std::max(width, 100);
    height = std::max(height, 50);

    // --------------------------------------------------------
    // Fixed text position
    // --------------------------------------------------------

    REAL offsetX =
        margin - bounds.left;

    REAL offsetY =
        margin + g_geometryCache.ascent;

    // 実際の時計文字の下端と上端
    g_clockTextBottom =
        offsetY + bounds.bottom + strokeWidthDIP / 2.0f;
    g_clockTextTop =
        offsetY + bounds.top - strokeWidthDIP / 2.0f;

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

    // Direct2DのDPI設定
    g_d2dRenderTarget->SetDpi(
        (FLOAT)dpi,
        (FLOAT)dpi);

    hr = g_d2dRenderTarget->BindDC(
        g_bitmapCache.memoryDC,
        &renderRect);

    if (FAILED(hr))
    {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    // Direct2DにDPIを設定
    g_d2dRenderTarget->SetDpi(
        (FLOAT)dpi,
        (FLOAT)dpi);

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
    // Begin drawing
    // --------------------------------------------------------

    g_d2dRenderTarget->BeginDraw();

    // 図形のアンチエイリアス
    g_d2dRenderTarget->SetAntialiasMode(
        D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    // 描画品質
    g_d2dRenderTarget->SetTextAntialiasMode(
        D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    // 背景を透明にする
    g_d2dRenderTarget->Clear(
        D2D1::ColorF(0, 0, 0, 0));


    // --------------------------------------------------------
    // Shadow
    // --------------------------------------------------------

    g_d2dRenderTarget->SetTransform(
        D2D1::Matrix3x2F::Translation(
            offsetX + g_settings.shadowOffsetX,
            offsetY + g_settings.shadowOffsetY));

    // Shadow outline
    if (g_settings.strokeWidth > 0.0f)
    {
        g_d2dRenderTarget->DrawGeometry(
            g_geometryCache.geometry.Get(),
            g_brushCache.shadowBrush.Get(),
            strokeWidthDIP + 2.0f,
            g_strokeStyle.Get());
    }


    // Shadow fill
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
            strokeWidthDIP,
            g_strokeStyle.Get());
    }

    
    // --------------------------------------------------------
    // Text Gradient
    // --------------------------------------------------------

    SYSTEMTIME gradientTime = {};
    GetLocalTime(&gradientTime);

    REAL peakX = bounds.left +
        textWidth * static_cast<REAL>(gradientTime.wSecond) / 59.0f;

    // 色2が影響する幅を文字列幅の25%にする
    REAL gradientWidth = textWidth * 0.2f;
    REAL gradientStartX = peakX - gradientWidth / 2.0f;
    REAL gradientEndX = peakX + gradientWidth / 2.0f;

    g_brushCache.gradientBrush->SetStartPoint(
        D2D1::Point2F(
            gradientStartX,
            0.0f));

    g_brushCache.gradientBrush->SetEndPoint(
        D2D1::Point2F(
            gradientEndX,
            0.0f));

    g_d2dRenderTarget->FillGeometry(
        g_geometryCache.geometry.Get(),
        g_brushCache.gradientBrush.Get());


    // --------------------------------------------------------
    // Restore transform
    // --------------------------------------------------------

    g_d2dRenderTarget->SetTransform(
        D2D1::Matrix3x2F::Identity());

    // --------------------------------------------------------
    // End drawing
    // --------------------------------------------------------

    hr = g_d2dRenderTarget->EndDraw();

    if (hr == D2DERR_RECREATE_TARGET)
    {
        ReleaseDC(nullptr, screenDC);
        RecreateRenderTarget();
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
    RenderClock();
}


// ============================================================
// Color selection
// ============================================================

void ChooseTextColor(Color& color)
{
    static COLORREF customColors[16] = {};

    CHOOSECOLORW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;
    dialog.rgbResult = RGB(color.GetR(), color.GetG(), color.GetB());
    dialog.lpCustColors = customColors;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;

    if (ChooseColorW(&dialog))
    {
        color = Color(
            255,
            GetRValue(dialog.rgbResult),
            GetGValue(dialog.rgbResult),
            GetBValue(dialog.rgbResult));

        InvalidateBrushCache();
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

    // 現在のDPIを取得
    UINT dpi = GetDpiForWindow(g_window);

    // ポイントからピクセルへ変換
    logFont.lfHeight =
        -MulDiv(
            (int)std::round(g_settings.fontSize * 10.0f),
            dpi,
            720);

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

    dialog.Flags =
        CF_SCREENFONTS |
        CF_INITTOLOGFONTSTRUCT;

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
        std::clamp(
            (REAL)dialog.iPointSize / 10.0f,
            6.0f,
            300.0f);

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

    AddItem(colorMenu, CMD_TEXT2_CUSTOM, L"文字色2を選択...");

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

    if (g_settings.strokeWidth == 0.0) CheckMenuItem(strokeMenu, CMD_STROKE_NONE, MF_BYCOMMAND | MF_CHECKED);
    if (g_settings.strokeWidth == 1.5) CheckMenuItem(strokeMenu, CMD_STROKE_THIN, MF_BYCOMMAND | MF_CHECKED);
    if (g_settings.strokeWidth == 3.0) CheckMenuItem(strokeMenu, CMD_STROKE_NORMAL, MF_BYCOMMAND | MF_CHECKED);
    if (g_settings.strokeWidth == 5.0) CheckMenuItem(strokeMenu, CMD_STROKE_THICK, MF_BYCOMMAND | MF_CHECKED);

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

    if (g_settings.fontSize == 40.0) CheckMenuItem(sizeMenu, CMD_SIZE_SMALL, MF_BYCOMMAND | MF_CHECKED);
    if (g_settings.fontSize == 64.0) CheckMenuItem(sizeMenu, CMD_SIZE_MEDIUM, MF_BYCOMMAND | MF_CHECKED);
    if (g_settings.fontSize == 96.0) CheckMenuItem(sizeMenu, CMD_SIZE_LARGE, MF_BYCOMMAND | MF_CHECKED);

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

    AppendMenuW(
        menu,
        MF_SEPARATOR,
        0,
        nullptr);

    AddItem(
        menu,
        CMD_AUTOSTART,
        L"Windows起動時に実行");

    if (g_autoStart) CheckMenuItem(menu, CMD_AUTOSTART, MF_BYCOMMAND | MF_CHECKED);

    // --------------------------------------------------------
    // Seconds display
    // --------------------------------------------------------

    AddItem(
        menu,
        CMD_SHOW_SECONDS,
        L"秒を表示");

    if (g_settings.showSeconds)
    {
        CheckMenuItem(
            menu,
            CMD_SHOW_SECONDS,
            MF_BYCOMMAND | MF_CHECKED);
    }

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

    InvalidateFontCache();
    InvalidateGeometryCache();
    InvalidateBrushCache();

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
        L"Native Win32 / DirectWrite & Direct2D Desktop Clock",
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
        ChooseTextColor(g_settings.textColor);
        return;
        
    case CMD_TEXT2_CUSTOM:
        ChooseTextColor(g_settings.textColor2);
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

    case CMD_AUTOSTART:
    {
        bool newState = !g_autoStart;

        if (SetAutoStart(newState))
        {
            g_autoStart = newState;
            SaveSettings();
        }
        else
        {
            MessageBoxW(
                g_window,
                L"自動起動の設定に失敗しました。",
                APP_NAME,
                MB_OK | MB_ICONWARNING);
        }

        return;
    }

    case CMD_SHOW_SECONDS:
    {
        g_settings.showSeconds =
            !g_settings.showSeconds;

        InvalidateGeometryCache();

        RenderClock();
        SaveSettings();

        return;
    }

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

    case WM_CREATE:
    {
        CreatePopupWindow();
        return 0;
    }

    
    case WM_LBUTTONDOWN:
    {
        HidePopup();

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
        if (!g_trackingMouse)
        {
            TRACKMOUSEEVENT tme = {};

            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;

            if (TrackMouseEvent(&tme))
            {
                g_trackingMouse = true;
            }
        }

        if (g_dragging)
        {
            HidePopup();

            POINT point;
            GetCursorPos(&point);

            int newX = point.x - g_dragOffset.x;
            int newY = point.y - g_dragOffset.y;

            SetWindowPos(hwnd, HWND_TOPMOST, newX, newY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            
            g_settings.x = newX;
            g_settings.y = newY;
        }
        else {
            ShowPopup();
        }

        return 0;
    }

    case WM_MOUSELEAVE:
    {
        g_trackingMouse = false;
        return 0;
    }

    case WM_RBUTTONUP:
    {
        ShowContextMenu();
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

        if (g_popupVisible)
        {
            UpdatePopupPosition();
        }

        return 0;
    }

    // --------------------------------------------------------
    // Clock timer
    // --------------------------------------------------------

    case WM_TIMER:
    {
        // --------------------------------------------------------
        // Clock timer
        // --------------------------------------------------------

        if (wParam == CLOCK_TIMER_ID)
        {
            UpdateClock();

            return 0;
        }

        // --------------------------------------------------------
        // Popup refresh timer
        // --------------------------------------------------------

        if (wParam == POPUP_TIMER_ID)
        {
            if (g_popupVisible)
            {
                RenderPopup();
            }

            return 0;
        }

        // --------------------------------------------------------
        // Popup mouse tracking timer
        // --------------------------------------------------------

        if (wParam == POPUP_TRACK_TIMER_ID)
        {
            if (g_popupVisible)
            {
                if (!IsCursorWithinPopupArea())
                {
                    HidePopup();
                }
            }

            return 0;
        }

        return 0;
    }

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
    // DPI changed
    // --------------------------------------------------------

    case WM_DPICHANGED:
    {
        RECT* suggestedRect =
            reinterpret_cast<RECT*>(lParam);

        SetWindowPos(
            hwnd,
            HWND_TOPMOST,
            suggestedRect->left,
            suggestedRect->top,
            suggestedRect->right - suggestedRect->left,
            suggestedRect->bottom - suggestedRect->top,
            SWP_NOACTIVATE);

        // Clock rendering resources
        InvalidateFontCache();
        InvalidateGeometryCache();
        InvalidateBrushCache();

        // Popup rendering resources
        ReleasePopupResources();

        g_lastTime.clear();

        RenderClock();

        if (g_popupVisible)
        {
            RenderPopup();
        }

        return 0;
    }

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

        HidePopup();

        RemoveTrayIcon();

        ReleasePopupResources();

        ReleaseRendering();

        if (g_hwndPopup)
        {
            DestroyWindow(g_hwndPopup);

            g_hwndPopup = nullptr;
        }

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

    // DPI awareness
    SetProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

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
        1000,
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

    return (int)message.wParam;
}

// ============================================================
// End of main.cpp
// ============================================================
