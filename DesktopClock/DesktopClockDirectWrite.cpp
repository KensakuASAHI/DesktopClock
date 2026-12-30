// ============================================================
// DesktopClock
//   Win32 / Direct2D / DirectWrite によるデスクトップ時計
//
// 構成
//   Settings / SettingsStore : 設定値と INI への読み書き
//   LayeredSurface           : 透過ウィンドウ用の描画面 (DIB + Direct2D)
//   ClockRenderer            : 時計文字の描画
//   DatePopup                : 日付ポップアップ
//   DesktopClockApp          : ウィンドウ、メニュー、トレイ、メッセージ処理
// ============================================================

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <string>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

#define RETURN_IF_FAILED(expression)            \
    do                                          \
    {                                           \
        const HRESULT hrResult = (expression);  \
        if (FAILED(hrResult))                   \
            return hrResult;                    \
    } while (false)

namespace
{

// ============================================================
// 定数
// ============================================================

constexpr wchar_t APP_NAME[] = L"DesktopClock";
constexpr wchar_t CLOCK_CLASS_NAME[] = L"DesktopClockWindow";
constexpr wchar_t POPUP_CLASS_NAME[] = L"DesktopClockPopup";
constexpr wchar_t DEFAULT_FONT_NAME[] = L"Segoe UI";

constexpr UINT WM_TRAY = WM_APP + 1;

constexpr UINT_PTR CLOCK_TIMER_ID = 1;
constexpr UINT_PTR POPUP_TRACK_TIMER_ID = 2;
constexpr UINT POPUP_TRACK_INTERVAL_MS = 100;

constexpr float MIN_FONT_SIZE = 6.0f;
constexpr float MAX_FONT_SIZE = 300.0f;
constexpr float MAX_STROKE_WIDTH = 15.0f;
constexpr float MAX_SHADOW_OFFSET = 20.0f;

// 0xAARRGGBB
using ARGB = DWORD;

enum Command : UINT
{
    CMD_TEXT_WHITE = 2001,
    CMD_TEXT_BLACK,
    CMD_TEXT_CYAN,
    CMD_TEXT_GREEN,
    CMD_TEXT_ORANGE,
    CMD_TEXT_PINK,
    CMD_TEXT_CUSTOM,
    CMD_TEXT2_CUSTOM,

    CMD_STROKE_NONE = 2101,
    CMD_STROKE_THIN,
    CMD_STROKE_NORMAL,
    CMD_STROKE_THICK,

    CMD_STROKE_BLACK = 2110,
    CMD_STROKE_WHITE,
    CMD_STROKE_GRAY,
    CMD_STROKE_CUSTOM,

    CMD_SIZE_SMALL = 2201,
    CMD_SIZE_MEDIUM,
    CMD_SIZE_LARGE,

    CMD_FONT = 2301,
    CMD_RESET,
    CMD_ABOUT,
    CMD_QUIT,
    CMD_AUTOSTART,
    CMD_SHOW_SECONDS
};

// メニューの選択肢。項目の追加や変更はこの表だけで済む。
template <typename T>
struct Preset
{
    UINT command;
    const wchar_t* label;
    T value;
};

constexpr Preset<ARGB> TEXT_COLOR_PRESETS[] = {
    { CMD_TEXT_WHITE,  L"ホワイト", 0xFFFFFFFF },
    { CMD_TEXT_BLACK,  L"ブラック", 0xFF000000 },
    { CMD_TEXT_CYAN,   L"シアン",   0xFF00FFFF },
    { CMD_TEXT_GREEN,  L"グリーン", 0xFF00FF00 },
    { CMD_TEXT_ORANGE, L"オレンジ", 0xFFFFA500 },
    { CMD_TEXT_PINK,   L"ピンク",   0xFFFF69B4 },
};

constexpr Preset<ARGB> STROKE_COLOR_PRESETS[] = {
    { CMD_STROKE_BLACK, L"色: ブラック",     0xFF000000 },
    { CMD_STROKE_WHITE, L"色: ホワイト",     0xFFFFFFFF },
    { CMD_STROKE_GRAY,  L"色: ダークグレー", 0xFF404040 },
};

constexpr Preset<float> STROKE_WIDTH_PRESETS[] = {
    { CMD_STROKE_NONE,   L"太さ: なし",         0.0f },
    { CMD_STROKE_THIN,   L"太さ: 細い (1.5pt)", 1.5f },
    { CMD_STROKE_NORMAL, L"太さ: 標準 (3.0pt)", 3.0f },
    { CMD_STROKE_THICK,  L"太さ: 太い (5.0pt)", 5.0f },
};

constexpr Preset<float> FONT_SIZE_PRESETS[] = {
    { CMD_SIZE_SMALL,  L"小 (40pt)", 40.0f },
    { CMD_SIZE_MEDIUM, L"中 (64pt)", 64.0f },
    { CMD_SIZE_LARGE,  L"大 (96pt)", 96.0f },
};

// ============================================================
// ユーティリティ
// ============================================================

constexpr float PtToDip(float pt)
{
    return pt * (96.0f / 72.0f);
}

int DipToPixelCeil(float dip, UINT dpi)
{
    return static_cast<int>(std::ceil(dip * static_cast<float>(dpi) / 96.0f));
}

UINT GetWindowDpi(HWND window)
{
    const UINT dpi = GetDpiForWindow(window);
    return dpi != 0 ? dpi : 96;
}

HRESULT LastErrorAsHresult()
{
    const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    return FAILED(hr) ? hr : E_FAIL;
}

D2D1_COLOR_F ToD2DColor(ARGB color)
{
    return D2D1::ColorF(
        color & 0x00FFFFFF,
        static_cast<float>(color >> 24) / 255.0f);
}

COLORREF ToColorRef(ARGB color)
{
    return RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
}

ARGB ToOpaqueArgb(COLORREF color)
{
    return 0xFF000000u |
        (static_cast<ARGB>(GetRValue(color)) << 16) |
        (static_cast<ARGB>(GetGValue(color)) << 8) |
        static_cast<ARGB>(GetBValue(color));
}

// FW_DONTCARE (0) は「指定なし」なので標準の太さとして扱う。
int NormalizeFontWeight(int weight)
{
    return weight <= 0 ? FW_NORMAL : std::clamp(weight, 100, 900);
}

std::wstring GetExecutablePath()
{
    std::wstring path(MAX_PATH, L'\0');

    for (;;)
    {
        const DWORD length = GetModuleFileNameW(
            nullptr, path.data(), static_cast<DWORD>(path.size()));

        if (length < path.size())
        {
            path.resize(length);
            return path;
        }

        path.resize(path.size() * 2);
    }
}

// wWinMain の間 COM を有効にする。
class ComScope
{
public:
    ComScope()
        : m_initialized(SUCCEEDED(
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    {
    }

    ~ComScope()
    {
        if (m_initialized)
            CoUninitialize();
    }

    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    bool m_initialized;
};

// ============================================================
// 設定
// ============================================================

// ここの初期値が、初回起動時と「初期状態に戻す」の両方で使われる。
struct Settings
{
    int x = 200;
    int y = 200;

    std::wstring fontName = DEFAULT_FONT_NAME;
    float fontSize = 64.0f;     // pt
    int fontWeight = FW_NORMAL;
    bool italic = false;

    ARGB textColor = 0xFF00FFFF;
    ARGB textColor2 = 0xFF00FF00;
    ARGB strokeColor = 0xFF00FFFF;
    float strokeWidth = 1.5f;   // pt

    float shadowOffsetX = 0.0f; // DIP
    float shadowOffsetY = 2.0f; // DIP
    BYTE shadowAlpha = 110;

    bool showSeconds = true;
};

// 実行ファイルと同じ場所の INI ファイルに設定を保存する。
class SettingsStore
{
public:
    SettingsStore()
        : m_path(GetExecutablePath())
    {
        const size_t dot = m_path.find_last_of(L'.');

        if (dot != std::wstring::npos)
            m_path.resize(dot);

        m_path += L".ini";
    }

    Settings Load() const
    {
        const Settings defaults;
        Settings s;

        s.x = ReadInt(L"Window", L"X", defaults.x);
        s.y = ReadInt(L"Window", L"Y", defaults.y);

        s.fontName = ReadString(L"Font", L"Name", defaults.fontName.c_str());

        if (s.fontName.empty())
            s.fontName = defaults.fontName;

        s.fontSize = ReadFloat(L"Font", L"Size", defaults.fontSize);

        if (s.fontSize < MIN_FONT_SIZE || s.fontSize > MAX_FONT_SIZE)
            s.fontSize = defaults.fontSize;

        s.fontWeight = NormalizeFontWeight(
            ReadInt(L"Font", L"Weight", defaults.fontWeight));
        s.italic = ReadBool(L"Font", L"Italic", defaults.italic);

        s.textColor = ReadColor(L"TextColor", defaults.textColor);
        s.textColor2 = ReadColor(L"TextColor2", defaults.textColor2);
        s.strokeColor = ReadColor(L"StrokeColor", defaults.strokeColor);
        s.strokeWidth = std::clamp(
            ReadFloat(L"Style", L"StrokeWidth", defaults.strokeWidth),
            0.0f, MAX_STROKE_WIDTH);

        s.shadowOffsetX = std::clamp(
            ReadFloat(L"Shadow", L"OffsetX", defaults.shadowOffsetX),
            -MAX_SHADOW_OFFSET, MAX_SHADOW_OFFSET);
        s.shadowOffsetY = std::clamp(
            ReadFloat(L"Shadow", L"OffsetY", defaults.shadowOffsetY),
            -MAX_SHADOW_OFFSET, MAX_SHADOW_OFFSET);
        s.shadowAlpha = static_cast<BYTE>(std::clamp(
            ReadInt(L"Shadow", L"Alpha", defaults.shadowAlpha), 0, 255));

        s.showSeconds =
            ReadBool(L"General", L"ShowSeconds", defaults.showSeconds);

        return s;
    }

    void Save(const Settings& s) const
    {
        WriteInt(L"Window", L"X", s.x);
        WriteInt(L"Window", L"Y", s.y);

        WriteString(L"Font", L"Name", s.fontName.c_str());
        WriteFloat(L"Font", L"Size", s.fontSize);
        WriteInt(L"Font", L"Weight", s.fontWeight);
        WriteInt(L"Font", L"Italic", s.italic);

        WriteColor(L"TextColor", s.textColor);
        WriteColor(L"TextColor2", s.textColor2);
        WriteColor(L"StrokeColor", s.strokeColor);
        WriteFloat(L"Style", L"StrokeWidth", s.strokeWidth);

        WriteFloat(L"Shadow", L"OffsetX", s.shadowOffsetX);
        WriteFloat(L"Shadow", L"OffsetY", s.shadowOffsetY);
        WriteInt(L"Shadow", L"Alpha", s.shadowAlpha);

        WriteInt(L"General", L"ShowSeconds", s.showSeconds);
    }

private:
    std::wstring ReadString(
        const wchar_t* section,
        const wchar_t* key,
        const wchar_t* fallback) const
    {
        wchar_t buffer[256] = {};

        GetPrivateProfileStringW(
            section, key, fallback,
            buffer, ARRAYSIZE(buffer), m_path.c_str());

        return buffer;
    }

    int ReadInt(
        const wchar_t* section, const wchar_t* key, int fallback) const
    {
        return static_cast<int>(GetPrivateProfileIntW(
            section, key, fallback, m_path.c_str()));
    }

    bool ReadBool(
        const wchar_t* section, const wchar_t* key, bool fallback) const
    {
        return ReadInt(section, key, fallback) != 0;
    }

    // 数値として読めない値は初期値に置き換える。
    float ReadFloat(
        const wchar_t* section, const wchar_t* key, float fallback) const
    {
        const std::wstring text = ReadString(section, key, L"");
        wchar_t* end = nullptr;
        const float value = std::wcstof(text.c_str(), &end);

        return end != text.c_str() && std::isfinite(value) ? value : fallback;
    }

    ARGB ReadColor(const wchar_t* key, ARGB fallback) const
    {
        const std::wstring text = ReadString(L"Style", key, L"");
        wchar_t* end = nullptr;
        const ARGB value = std::wcstoul(text.c_str(), &end, 16);

        return end != text.c_str() ? value : fallback;
    }

    void WriteString(
        const wchar_t* section,
        const wchar_t* key,
        const wchar_t* value) const
    {
        WritePrivateProfileStringW(section, key, value, m_path.c_str());
    }

    void WriteInt(
        const wchar_t* section, const wchar_t* key, int value) const
    {
        WriteString(section, key, std::to_wstring(value).c_str());
    }

    void WriteFloat(
        const wchar_t* section, const wchar_t* key, float value) const
    {
        wchar_t buffer[32] = {};
        swprintf_s(buffer, L"%.2f", value);
        WriteString(section, key, buffer);
    }

    void WriteColor(const wchar_t* key, ARGB value) const
    {
        wchar_t buffer[16] = {};
        swprintf_s(buffer, L"%08X", static_cast<unsigned int>(value));
        WriteString(L"Style", key, buffer);
    }

    std::wstring m_path;
};

// ============================================================
// 自動起動 (スタートアップフォルダーのショートカット)
// ============================================================

std::wstring GetStartupShortcutPath()
{
    PWSTR folder = nullptr;
    std::wstring result;

    if (SUCCEEDED(SHGetKnownFolderPath(
        FOLDERID_Startup, 0, nullptr, &folder)))
    {
        result = std::wstring(folder) + L"\\DesktopClock.lnk";
    }

    // 失敗時も解放が必要 (nullptr は無害)
    CoTaskMemFree(folder);

    return result;
}

bool IsAutoStartEnabled()
{
    const std::wstring path = GetStartupShortcutPath();

    return !path.empty() &&
        GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

HRESULT CreateShortcut(const std::wstring& shortcutPath)
{
    const std::wstring exePath = GetExecutablePath();
    const std::wstring folder =
        exePath.substr(0, exePath.find_last_of(L'\\'));

    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;

    RETURN_IF_FAILED(CoCreateInstance(
        CLSID_ShellLink,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(link.GetAddressOf())));
    RETURN_IF_FAILED(link->SetPath(exePath.c_str()));
    RETURN_IF_FAILED(link->SetWorkingDirectory(folder.c_str()));
    RETURN_IF_FAILED(link.As(&file));

    return file->Save(shortcutPath.c_str(), TRUE);
}

bool SetAutoStart(bool enable)
{
    const std::wstring path = GetStartupShortcutPath();

    if (path.empty())
        return false;

    if (enable)
        return SUCCEEDED(CreateShortcut(path));

    return DeleteFileW(path.c_str()) ||
        GetLastError() == ERROR_FILE_NOT_FOUND;
}

// ============================================================
// Direct2D / DirectWrite ファクトリ
// ============================================================

struct GraphicsFactories
{
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> dwrite;

    HRESULT Initialize()
    {
        RETURN_IF_FAILED(D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            d2d.GetAddressOf()));

        return DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwrite.GetAddressOf()));
    }
};

// ============================================================
// LayeredSurface
//   32bit DIB に Direct2D で描画し、UpdateLayeredWindow で表示する。
// ============================================================

class LayeredSurface
{
public:
    LayeredSurface() = default;
    ~LayeredSurface() { ReleaseBitmap(); }

    LayeredSurface(const LayeredSurface&) = delete;
    LayeredSurface& operator=(const LayeredSurface&) = delete;

    // 指定サイズ (ピクセル) で描画できる状態にする。
    HRESULT Prepare(ID2D1Factory* factory, SIZE size, UINT dpi)
    {
        RETURN_IF_FAILED(EnsureBitmap(size));

        if (!m_target)
        {
            const auto properties = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(
                    DXGI_FORMAT_B8G8R8A8_UNORM,
                    D2D1_ALPHA_MODE_PREMULTIPLIED));

            RETURN_IF_FAILED(factory->CreateDCRenderTarget(
                &properties, m_target.GetAddressOf()));
        }

        const RECT rect = { 0, 0, size.cx, size.cy };
        RETURN_IF_FAILED(m_target->BindDC(m_dc, &rect));

        m_target->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        m_size = size;

        return S_OK;
    }

    ID2D1DCRenderTarget* Target() const { return m_target.Get(); }
    SIZE Size() const { return m_size; }

    // 透明な背景で描画を開始する。
    void BeginDraw()
    {
        m_target->BeginDraw();
        m_target->SetTransform(D2D1::Matrix3x2F::Identity());
        m_target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        m_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        m_target->Clear(D2D1::ColorF(0, 0.0f));
    }

    HRESULT Present(HWND window, POINT position)
    {
        POINT source = {};
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };

        return UpdateLayeredWindow(
            window, nullptr, &position, &m_size,
            m_dc, &source, 0, &blend, ULW_ALPHA)
            ? S_OK
            : LastErrorAsHresult();
    }

    // 描画先が失われたときに呼ぶ。次の Prepare で作り直される。
    void DiscardTarget() { m_target.Reset(); }

private:
    HRESULT EnsureBitmap(SIZE size)
    {
        if (size.cx <= 0 || size.cy <= 0)
            return E_INVALIDARG;

        if (m_bitmap &&
            m_capacity.cx >= size.cx &&
            m_capacity.cy >= size.cy)
        {
            return S_OK;
        }

        ReleaseBitmap();

        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = size.cx;
        info.bmiHeader.biHeight = -size.cy;     // 上から下へ並べる
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        void* pixels = nullptr;

        m_dc = CreateCompatibleDC(nullptr);

        if (!m_dc)
            return LastErrorAsHresult();

        m_bitmap = CreateDIBSection(
            nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);

        if (!m_bitmap)
        {
            ReleaseBitmap();
            return E_OUTOFMEMORY;
        }

        m_oldBitmap = SelectObject(m_dc, m_bitmap);

        if (!m_oldBitmap)
        {
            ReleaseBitmap();
            return E_FAIL;
        }

        m_capacity = size;

        return S_OK;
    }

    void ReleaseBitmap()
    {
        if (m_oldBitmap)
            SelectObject(m_dc, m_oldBitmap);

        if (m_bitmap)
            DeleteObject(m_bitmap);

        if (m_dc)
            DeleteDC(m_dc);

        m_oldBitmap = nullptr;
        m_bitmap = nullptr;
        m_dc = nullptr;
        m_capacity = {};
    }

    HDC m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_oldBitmap = nullptr;
    SIZE m_capacity = {};
    SIZE m_size = {};
    ComPtr<ID2D1DCRenderTarget> m_target;
};

bool IsTargetLost(HRESULT hr)
{
    return hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET);
}

// ============================================================
// ClockRenderer
// ============================================================

class ClockRenderer
{
public:
    explicit ClockRenderer(const GraphicsFactories& factories)
        : m_factories(factories)
    {
    }

    HRESULT Initialize()
    {
        return m_factories.d2d->CreateStrokeStyle(
            D2D1::StrokeStyleProperties(
                D2D1_CAP_STYLE_ROUND,
                D2D1_CAP_STYLE_ROUND,
                D2D1_CAP_STYLE_ROUND,
                D2D1_LINE_JOIN_ROUND),
            nullptr,
            0,
            m_strokeStyle.GetAddressOf());
    }

    HRESULT Render(
        HWND window, const Settings& settings, const SYSTEMTIME& now)
    {
        const HRESULT hr = RenderCore(window, settings, now);

        if (IsTargetLost(hr))
        {
            // ブラシは描画先に属するので一緒に破棄する。
            m_gradientBrush.Reset();
            m_solidBrush.Reset();
            m_surface.DiscardTarget();
        }

        return hr;
    }

    // 文字の上端と下端 (輪郭線を含む、ウィンドウ上端からの DIP)
    float TextTop() const { return m_textTop; }
    float TextBottom() const { return m_textBottom; }

private:
    // 文字コード上、数字の直後が ':' なので '0' からの差で引ける。
    static constexpr UINT32 GLYPH_COUNT = 11;
    static constexpr UINT32 COLON_INDEX = 10;
    static_assert(L':' == L'0' + COLON_INDEX);

    // 長さはすべて em 単位 (フォントサイズを掛けると DIP になる)
    struct Font
    {
        std::wstring name;
        int weight = 0;
        bool italic = false;

        ComPtr<IDWriteFontFace> face;
        std::array<UINT16, GLYPH_COUNT> glyphs = {};
        std::array<float, GLYPH_COUNT> advances = {};
        float maxDigitAdvance = 0.0f;
        float ascent = 0.0f;
        float descent = 0.0f;
    };

    struct TextShape
    {
        std::wstring text;
        float sizeDip = 0.0f;
        ComPtr<ID2D1PathGeometry> geometry;
        D2D1_RECT_F bounds = {};
    };

    static std::wstring FormatTime(const SYSTEMTIME& now, bool showSeconds)
    {
        wchar_t buffer[16] = {};

        if (showSeconds)
        {
            swprintf_s(buffer, L"%02d:%02d:%02d",
                now.wHour, now.wMinute, now.wSecond);
        }
        else
        {
            swprintf_s(buffer, L"%02d:%02d", now.wHour, now.wMinute);
        }

        return buffer;
    }

    HRESULT RenderCore(
        HWND window, const Settings& settings, const SYSTEMTIME& now)
    {
        const float fontSizeDip = PtToDip(settings.fontSize);
        const float strokeDip = PtToDip(settings.strokeWidth);

        RETURN_IF_FAILED(UpdateFont(settings));
        RETURN_IF_FAILED(UpdateShape(
            FormatTime(now, settings.showSeconds), fontSizeDip));

        // ウィンドウの大きさは最も広い数字を基準にし、時刻によらず固定する。
        const float digits = settings.showSeconds ? 6.0f : 4.0f;
        const float colons = settings.showSeconds ? 2.0f : 1.0f;
        const float maxTextWidth = fontSizeDip *
            (digits * m_font.maxDigitAdvance +
             colons * m_font.advances[COLON_INDEX]);
        const float textHeight =
            fontSizeDip * (m_font.ascent + m_font.descent);

        const float margin = strokeDip * 2.0f + 12.0f;
        const float padding = margin * 2.0f + 8.0f;
        const UINT dpi = GetWindowDpi(window);

        const SIZE size = {
            std::max(100, DipToPixelCeil(
                std::max(maxTextWidth + padding, 100.0f), dpi)),
            std::max(50, DipToPixelCeil(
                std::max(textHeight + padding, 50.0f), dpi))
        };

        // 文字の左端とベースラインの位置
        const D2D1_POINT_2F origin = {
            margin - m_shape.bounds.left,
            margin + fontSizeDip * m_font.ascent
        };

        m_textTop = origin.y + m_shape.bounds.top - strokeDip / 2.0f;
        m_textBottom = origin.y + m_shape.bounds.bottom + strokeDip / 2.0f;

        RETURN_IF_FAILED(m_surface.Prepare(m_factories.d2d.Get(), size, dpi));
        RETURN_IF_FAILED(UpdateBrushes(settings));

        m_surface.BeginDraw();
        DrawClock(settings, origin, strokeDip, now.wSecond);
        RETURN_IF_FAILED(m_surface.Target()->EndDraw());

        return m_surface.Present(window, { settings.x, settings.y });
    }

    void DrawClock(
        const Settings& settings,
        D2D1_POINT_2F origin,
        float strokeDip,
        int second)
    {
        ID2D1DCRenderTarget* const target = m_surface.Target();
        ID2D1PathGeometry* const geometry = m_shape.geometry.Get();
        const bool hasStroke = strokeDip > 0.0f;

        // 影
        target->SetTransform(D2D1::Matrix3x2F::Translation(
            origin.x + settings.shadowOffsetX,
            origin.y + settings.shadowOffsetY));
        m_solidBrush->SetColor(
            D2D1::ColorF(0x000000, settings.shadowAlpha / 255.0f));

        if (hasStroke)
        {
            target->DrawGeometry(
                geometry, m_solidBrush.Get(),
                strokeDip + 2.0f, m_strokeStyle.Get());
        }

        target->FillGeometry(geometry, m_solidBrush.Get());

        // 輪郭線
        target->SetTransform(
            D2D1::Matrix3x2F::Translation(origin.x, origin.y));

        if (hasStroke)
        {
            m_solidBrush->SetColor(ToD2DColor(settings.strokeColor));
            target->DrawGeometry(
                geometry, m_solidBrush.Get(),
                strokeDip, m_strokeStyle.Get());
        }

        // 文字。色2の帯 (文字列幅の 20%) が 1 分かけて左から右へ移動する。
        const float textWidth = m_shape.bounds.right - m_shape.bounds.left;
        const float peakX =
            m_shape.bounds.left + textWidth * second / 59.0f;
        const float halfBand = textWidth * 0.1f;

        m_gradientBrush->SetStartPoint({ peakX - halfBand, 0.0f });
        m_gradientBrush->SetEndPoint({ peakX + halfBand, 0.0f });
        target->FillGeometry(geometry, m_gradientBrush.Get());

        target->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    HRESULT FindFont(const Settings& settings, IDWriteFont** font) const
    {
        ComPtr<IDWriteFontCollection> collection;
        ComPtr<IDWriteFontFamily> family;
        UINT32 index = 0;
        BOOL exists = FALSE;

        RETURN_IF_FAILED(m_factories.dwrite->GetSystemFontCollection(
            collection.GetAddressOf()));
        RETURN_IF_FAILED(collection->FindFamilyName(
            settings.fontName.c_str(), &index, &exists));

        if (!exists)
        {
            // フォントダイアログは "Segoe UI Light" のような GDI の
            // ファミリ名を返す。DirectWrite の名前と異なる場合は変換する。
            ComPtr<IDWriteGdiInterop> interop;
            LOGFONTW logFont = {};
            logFont.lfWeight = settings.fontWeight;
            logFont.lfItalic = settings.italic;
            logFont.lfCharSet = DEFAULT_CHARSET;
            wcsncpy_s(
                logFont.lfFaceName, settings.fontName.c_str(), _TRUNCATE);

            if (SUCCEEDED(m_factories.dwrite->GetGdiInterop(
                    interop.GetAddressOf())) &&
                SUCCEEDED(interop->CreateFontFromLOGFONT(&logFont, font)))
            {
                return S_OK;
            }

            RETURN_IF_FAILED(collection->FindFamilyName(
                DEFAULT_FONT_NAME, &index, &exists));

            if (!exists)
                return E_FAIL;
        }

        RETURN_IF_FAILED(
            collection->GetFontFamily(index, family.GetAddressOf()));

        return family->GetFirstMatchingFont(
            static_cast<DWRITE_FONT_WEIGHT>(settings.fontWeight),
            DWRITE_FONT_STRETCH_NORMAL,
            settings.italic
                ? DWRITE_FONT_STYLE_ITALIC
                : DWRITE_FONT_STYLE_NORMAL,
            font);
    }

    HRESULT UpdateFont(const Settings& settings)
    {
        if (m_font.face &&
            m_font.name == settings.fontName &&
            m_font.weight == settings.fontWeight &&
            m_font.italic == settings.italic)
        {
            return S_OK;
        }

        Font font;
        font.name = settings.fontName;
        font.weight = settings.fontWeight;
        font.italic = settings.italic;

        ComPtr<IDWriteFont> match;
        RETURN_IF_FAILED(FindFont(settings, match.GetAddressOf()));
        RETURN_IF_FAILED(match->CreateFontFace(font.face.GetAddressOf()));

        std::array<UINT32, GLYPH_COUNT> codePoints = {};

        for (UINT32 i = 0; i < GLYPH_COUNT; ++i)
            codePoints[i] = L'0' + i;

        std::array<DWRITE_GLYPH_METRICS, GLYPH_COUNT> glyphMetrics = {};

        RETURN_IF_FAILED(font.face->GetGlyphIndices(
            codePoints.data(), GLYPH_COUNT, font.glyphs.data()));
        RETURN_IF_FAILED(font.face->GetDesignGlyphMetrics(
            font.glyphs.data(), GLYPH_COUNT, glyphMetrics.data(), FALSE));

        DWRITE_FONT_METRICS metrics = {};
        font.face->GetMetrics(&metrics);

        if (metrics.designUnitsPerEm == 0)
            return E_FAIL;

        const float unitsPerEm = metrics.designUnitsPerEm;

        for (UINT32 i = 0; i < GLYPH_COUNT; ++i)
            font.advances[i] = glyphMetrics[i].advanceWidth / unitsPerEm;

        font.maxDigitAdvance = *std::max_element(
            font.advances.begin(), font.advances.begin() + COLON_INDEX);
        font.ascent = metrics.ascent / unitsPerEm;
        font.descent = metrics.descent / unitsPerEm;

        m_font = std::move(font);
        m_shape = {};

        return S_OK;
    }

    HRESULT UpdateShape(const std::wstring& text, float sizeDip)
    {
        if (m_shape.geometry &&
            m_shape.text == text &&
            m_shape.sizeDip == sizeDip)
        {
            return S_OK;
        }

        std::array<UINT16, 8> glyphs = {};      // 最長で "HH:MM:SS"
        std::array<float, 8> advances = {};

        if (text.size() > glyphs.size())
            return E_INVALIDARG;

        for (size_t i = 0; i < text.size(); ++i)
        {
            const size_t index = text[i] - L'0';
            glyphs[i] = m_font.glyphs[index];
            advances[i] = m_font.advances[index] * sizeDip;
        }

        TextShape shape;
        shape.text = text;
        shape.sizeDip = sizeDip;

        ComPtr<ID2D1GeometrySink> sink;

        RETURN_IF_FAILED(m_factories.d2d->CreatePathGeometry(
            shape.geometry.GetAddressOf()));
        RETURN_IF_FAILED(shape.geometry->Open(sink.GetAddressOf()));
        RETURN_IF_FAILED(m_font.face->GetGlyphRunOutline(
            sizeDip,
            glyphs.data(),
            advances.data(),
            nullptr,
            static_cast<UINT32>(text.size()),
            FALSE,
            FALSE,
            sink.Get()));
        RETURN_IF_FAILED(sink->Close());
        RETURN_IF_FAILED(shape.geometry->GetBounds(nullptr, &shape.bounds));

        m_shape = std::move(shape);

        return S_OK;
    }

    HRESULT UpdateBrushes(const Settings& settings)
    {
        ID2D1DCRenderTarget* const target = m_surface.Target();

        if (!m_solidBrush)
        {
            // 影と輪郭線で共用し、色は描画時に設定する。
            RETURN_IF_FAILED(target->CreateSolidColorBrush(
                D2D1::ColorF(0x000000), m_solidBrush.GetAddressOf()));
        }

        if (m_gradientBrush &&
            m_gradientColor == settings.textColor &&
            m_gradientColor2 == settings.textColor2)
        {
            return S_OK;
        }

        const D2D1_COLOR_F color = ToD2DColor(settings.textColor);
        const D2D1_COLOR_F color2 = ToD2DColor(settings.textColor2);
        const D2D1_GRADIENT_STOP stops[] = {
            { 0.0f, color },
            { 0.5f, color2 },
            { 1.0f, color },
        };

        ComPtr<ID2D1GradientStopCollection> collection;

        RETURN_IF_FAILED(target->CreateGradientStopCollection(
            stops,
            ARRAYSIZE(stops),
            D2D1_GAMMA_2_2,
            D2D1_EXTEND_MODE_CLAMP,
            collection.GetAddressOf()));

        m_gradientBrush.Reset();

        // 始点と終点は描画時に設定する。
        RETURN_IF_FAILED(target->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({ 0.0f, 0.0f }, { 1.0f, 0.0f }),
            collection.Get(),
            m_gradientBrush.GetAddressOf()));

        m_gradientColor = settings.textColor;
        m_gradientColor2 = settings.textColor2;

        return S_OK;
    }

    const GraphicsFactories& m_factories;
    ComPtr<ID2D1StrokeStyle> m_strokeStyle;

    LayeredSurface m_surface;
    ComPtr<ID2D1SolidColorBrush> m_solidBrush;
    ComPtr<ID2D1LinearGradientBrush> m_gradientBrush;
    ARGB m_gradientColor = 0;
    ARGB m_gradientColor2 = 0;

    Font m_font;
    TextShape m_shape;
    float m_textTop = 0.0f;
    float m_textBottom = 0.0f;
};

// ============================================================
// DatePopup
//   時計にマウスを重ねたときに日付と曜日を表示する。
// ============================================================

class DatePopup
{
public:
    explicit DatePopup(const GraphicsFactories& factories)
        : m_factories(factories)
    {
    }

    ~DatePopup()
    {
        if (m_window)
            DestroyWindow(m_window);
    }

    DatePopup(const DatePopup&) = delete;
    DatePopup& operator=(const DatePopup&) = delete;

    // 作成に失敗しても時計本体は動作する (Show が何もしなくなる)。
    void Create(HINSTANCE instance)
    {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = instance;
        wc.lpszClassName = POPUP_CLASS_NAME;

        if (!RegisterClassExW(&wc))
            return;

        m_window = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
            WS_EX_LAYERED | WS_EX_TRANSPARENT,
            POPUP_CLASS_NAME, L"", WS_POPUP,
            0, 0, WIDTH, HEIGHT,
            nullptr, nullptr, instance, nullptr);
    }

    bool IsVisible() const { return m_visible; }

    // 表示する。表示中なら内容と位置を更新する。
    bool Show(
        HWND clock, const ClockRenderer& renderer, const SYSTEMTIME& now)
    {
        if (!m_window)
            return false;

        const HRESULT hr = Render(clock, renderer, now);

        if (IsTargetLost(hr))
        {
            m_brush.Reset();
            m_surface.DiscardTarget();
        }

        if (FAILED(hr))
            return false;

        m_shownDay = now.wDay;

        if (!m_visible)
        {
            ShowWindow(m_window, SW_SHOWNOACTIVATE);
            m_visible = true;
        }

        return true;
    }

    void Hide()
    {
        if (m_visible)
        {
            ShowWindow(m_window, SW_HIDE);
            m_visible = false;
        }
    }

    bool NeedsDateUpdate(const SYSTEMTIME& now) const
    {
        return m_visible && m_shownDay != now.wDay;
    }

    // 時計ウィンドウの移動に追従する。
    void Follow(HWND clock, const ClockRenderer& renderer)
    {
        if (!m_visible)
            return;

        const POINT position =
            CalculatePosition(clock, renderer, m_surface.Size());

        SetWindowPos(
            m_window, HWND_TOPMOST, position.x, position.y, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
    }

    bool Contains(POINT point) const
    {
        RECT rect = {};

        return m_visible &&
            GetWindowRect(m_window, &rect) &&
            PtInRect(&rect, point);
    }

private:
    // DIP
    static constexpr int WIDTH = 170;
    static constexpr int HEIGHT = 38;
    static constexpr int GAP = 8;
    static constexpr float RADIUS = 8.0f;

    HRESULT Render(
        HWND clock, const ClockRenderer& renderer, const SYSTEMTIME& now)
    {
        static constexpr const wchar_t* WEEKDAYS[] = {
            L"日曜日", L"月曜日", L"火曜日", L"水曜日",
            L"木曜日", L"金曜日", L"土曜日"
        };

        const UINT dpi = GetWindowDpi(clock);
        const SIZE size = { MulDiv(WIDTH, dpi, 96), MulDiv(HEIGHT, dpi, 96) };

        RETURN_IF_FAILED(CreateTextFormats());
        RETURN_IF_FAILED(m_surface.Prepare(m_factories.d2d.Get(), size, dpi));

        ID2D1DCRenderTarget* const target = m_surface.Target();

        if (!m_brush)
        {
            RETURN_IF_FAILED(target->CreateSolidColorBrush(
                D2D1::ColorF(0x000000), m_brush.GetAddressOf()));
        }

        wchar_t date[32] = {};
        swprintf_s(date, L"%04d年%02d月%02d日",
            now.wYear, now.wMonth, now.wDay);

        const wchar_t* const weekday = WEEKDAYS[now.wDayOfWeek];
        const D2D1_ROUNDED_RECT frame = D2D1::RoundedRect(
            D2D1::RectF(0.5f, 0.5f, WIDTH - 0.5f, HEIGHT - 0.5f),
            RADIUS, RADIUS);

        m_surface.BeginDraw();

        m_brush->SetColor(D2D1::ColorF(0.10f, 0.12f, 0.16f, 0.94f));
        target->FillRoundedRectangle(frame, m_brush.Get());

        m_brush->SetColor(D2D1::ColorF(0.45f, 0.52f, 0.63f, 0.75f));
        target->DrawRoundedRectangle(frame, m_brush.Get(), 1.0f);

        m_brush->SetColor(D2D1::ColorF(0.82f, 0.86f, 0.92f));
        target->DrawText(
            date, static_cast<UINT32>(wcslen(date)), m_dateFormat.Get(),
            D2D1::RectF(8.0f, 4.0f, 116.0f, 34.0f), m_brush.Get());
        target->DrawText(
            weekday, static_cast<UINT32>(wcslen(weekday)),
            m_weekdayFormat.Get(),
            D2D1::RectF(110.0f, 4.0f, 162.0f, 34.0f), m_brush.Get());

        RETURN_IF_FAILED(target->EndDraw());

        return m_surface.Present(
            m_window, CalculatePosition(clock, renderer, size));
    }

    HRESULT CreateTextFormats()
    {
        if (!m_dateFormat)
        {
            RETURN_IF_FAILED(CreateTextFormat(
                DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_TEXT_ALIGNMENT_LEADING,
                m_dateFormat));
        }

        if (!m_weekdayFormat)
        {
            RETURN_IF_FAILED(CreateTextFormat(
                DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_TEXT_ALIGNMENT_TRAILING,
                m_weekdayFormat));
        }

        return S_OK;
    }

    HRESULT CreateTextFormat(
        DWRITE_FONT_WEIGHT weight,
        DWRITE_TEXT_ALIGNMENT alignment,
        ComPtr<IDWriteTextFormat>& format) const
    {
        RETURN_IF_FAILED(m_factories.dwrite->CreateTextFormat(
            DEFAULT_FONT_NAME,
            nullptr,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            14.0f,
            L"ja-JP",
            format.ReleaseAndGetAddressOf()));

        format->SetTextAlignment(alignment);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        return S_OK;
    }

    // 時計文字の下に中央揃えで置く。作業領域に収まらなければ上に置く。
    static POINT CalculatePosition(
        HWND clock, const ClockRenderer& renderer, SIZE size)
    {
        RECT clockRect = {};
        GetWindowRect(clock, &clockRect);

        const int dpi = static_cast<int>(GetWindowDpi(clock));
        const int gap = MulDiv(GAP, dpi, 96);
        const int textTop = clockRect.top + MulDiv(
            static_cast<int>(std::floor(renderer.TextTop())), dpi, 96);
        const int textBottom = clockRect.top + MulDiv(
            static_cast<int>(std::ceil(renderer.TextBottom())), dpi, 96);

        POINT position = {
            (clockRect.left + clockRect.right) / 2 - size.cx / 2,
            textBottom + gap
        };

        MONITORINFO monitor = {};
        monitor.cbSize = sizeof(monitor);

        if (GetMonitorInfoW(
            MonitorFromWindow(clock, MONITOR_DEFAULTTONEAREST), &monitor))
        {
            const RECT& work = monitor.rcWork;

            if (position.y + size.cy > work.bottom)
                position.y = textTop - size.cy - gap;

            position.x = std::clamp(
                position.x, work.left,
                std::max(work.left, work.right - size.cx));
            position.y = std::clamp(
                position.y, work.top,
                std::max(work.top, work.bottom - size.cy));
        }

        return position;
    }

    const GraphicsFactories& m_factories;
    HWND m_window = nullptr;
    bool m_visible = false;
    WORD m_shownDay = 0;

    LayeredSurface m_surface;
    ComPtr<ID2D1SolidColorBrush> m_brush;
    ComPtr<IDWriteTextFormat> m_dateFormat;
    ComPtr<IDWriteTextFormat> m_weekdayFormat;
};

// ============================================================
// メニュー作成の補助
// ============================================================

void AddItem(
    HMENU menu, UINT command, const wchar_t* label, bool checked = false)
{
    AppendMenuW(
        menu, MF_STRING | (checked ? MF_CHECKED : 0), command, label);
}

void AddSeparator(HMENU menu)
{
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
}

void AddSubmenu(HMENU menu, HMENU submenu, const wchar_t* label)
{
    AppendMenuW(
        menu, MF_POPUP, reinterpret_cast<UINT_PTR>(submenu), label);
}

template <typename T, size_t N>
void AddPresets(HMENU menu, const Preset<T> (&presets)[N])
{
    for (const auto& preset : presets)
        AddItem(menu, preset.command, preset.label);
}

// 現在の値と一致する項目にチェックを付ける。
template <typename T, size_t N>
void AddPresets(HMENU menu, const Preset<T> (&presets)[N], T current)
{
    for (const auto& preset : presets)
        AddItem(menu, preset.command, preset.label, preset.value == current);
}

// command に対応する選択肢があれば target に設定する。
template <typename T, size_t N>
bool ApplyPreset(const Preset<T> (&presets)[N], UINT command, T& target)
{
    for (const auto& preset : presets)
    {
        if (preset.command == command)
        {
            target = preset.value;
            return true;
        }
    }

    return false;
}

// ============================================================
// DesktopClockApp
// ============================================================

class DesktopClockApp
{
public:
    explicit DesktopClockApp(HINSTANCE instance)
        : m_instance(instance),
          m_settings(m_store.Load()),
          m_renderer(m_factories),
          m_popup(m_factories)
    {
    }

    DesktopClockApp(const DesktopClockApp&) = delete;
    DesktopClockApp& operator=(const DesktopClockApp&) = delete;

    int Run()
    {
        if (FAILED(m_factories.Initialize()) ||
            FAILED(m_renderer.Initialize()))
        {
            return Fail(L"Direct2D / DirectWriteの初期化に失敗しました。");
        }

        if (!RegisterWindowClass())
            return Fail(L"ウィンドウクラスの登録に失敗しました。");

        if (!CreateClockWindow())
            return Fail(L"時計ウィンドウの作成に失敗しました。");

        m_popup.Create(m_instance);
        AddTrayIcon();

        Tick();
        EnsureOnScreen();
        ShowWindow(m_window, SW_SHOWNOACTIVATE);

        MSG message = {};

        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        return static_cast<int>(message.wParam);
    }

private:
    // --------------------------------------------------------
    // 初期化
    // --------------------------------------------------------

    static int Fail(const wchar_t* text)
    {
        MessageBoxW(nullptr, text, APP_NAME, MB_OK | MB_ICONERROR);
        return 1;
    }

    bool RegisterWindowClass() const
    {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = m_instance;
        wc.lpszClassName = CLOCK_CLASS_NAME;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = wc.hIcon;

        return RegisterClassExW(&wc) != 0;
    }

    bool CreateClockWindow()
    {
        // 大きさは最初の描画で決まる。
        m_window = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOPMOST |
            WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            CLOCK_CLASS_NAME, APP_NAME, WS_POPUP,
            m_settings.x, m_settings.y, 420, 140,
            nullptr, nullptr, m_instance, this);

        return m_window != nullptr;
    }

    // --------------------------------------------------------
    // 描画と更新
    // --------------------------------------------------------

    void Render()
    {
        SYSTEMTIME now = {};
        GetLocalTime(&now);
        m_renderer.Render(m_window, m_settings, now);
    }

    // 1 秒ごとの更新。次の秒の境目に合わせてタイマーを掛け直すので、
    // タイマーの遅れが蓄積しない。
    void Tick()
    {
        SYSTEMTIME now = {};
        GetLocalTime(&now);

        m_renderer.Render(m_window, m_settings, now);

        if (m_popup.NeedsDateUpdate(now))
            m_popup.Show(m_window, m_renderer, now);

        GetLocalTime(&now);
        SetTimer(
            m_window, CLOCK_TIMER_ID, 1005 - now.wMilliseconds, nullptr);
    }

    void ApplySettings()
    {
        Render();
        m_store.Save(m_settings);
    }

    // --------------------------------------------------------
    // ポップアップ
    // --------------------------------------------------------

    void ShowDatePopup()
    {
        if (m_popup.IsVisible())
            return;

        SYSTEMTIME now = {};
        GetLocalTime(&now);

        if (m_popup.Show(m_window, m_renderer, now))
        {
            SetTimer(
                m_window, POPUP_TRACK_TIMER_ID,
                POPUP_TRACK_INTERVAL_MS, nullptr);
        }
    }

    void HideDatePopup()
    {
        KillTimer(m_window, POPUP_TRACK_TIMER_ID);
        m_popup.Hide();
    }

    // カーソルが時計とポップアップの両方から外れたら閉じる。
    void TrackCursor()
    {
        POINT cursor = {};
        RECT clockRect = {};

        const bool inside =
            GetCursorPos(&cursor) &&
            ((GetWindowRect(m_window, &clockRect) &&
              PtInRect(&clockRect, cursor)) ||
             m_popup.Contains(cursor));

        if (!inside)
            HideDatePopup();
    }

    // --------------------------------------------------------
    // ドラッグ移動
    // --------------------------------------------------------

    void BeginDrag()
    {
        HideDatePopup();

        POINT cursor = {};
        RECT rect = {};
        GetCursorPos(&cursor);
        GetWindowRect(m_window, &rect);

        m_dragOffset = { cursor.x - rect.left, cursor.y - rect.top };
        m_dragging = true;
        SetCapture(m_window);
    }

    void Drag()
    {
        POINT cursor = {};
        GetCursorPos(&cursor);

        // m_settings の座標は WM_MOVE で更新される。
        SetWindowPos(
            m_window, HWND_TOPMOST,
            cursor.x - m_dragOffset.x, cursor.y - m_dragOffset.y, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE);
    }

    // ボタンを離したときと、他の要因でキャプチャを失ったときの両方で呼ばれる。
    void EndDrag()
    {
        if (m_dragging)
        {
            m_dragging = false;
            m_store.Save(m_settings);
        }
    }

    // --------------------------------------------------------
    // モニター
    // --------------------------------------------------------

    struct VisibilityCheck
    {
        RECT window;
        bool visible;
    };

    static BOOL CALLBACK CheckMonitor(
        HMONITOR, HDC, LPRECT monitor, LPARAM parameter)
    {
        auto& check = *reinterpret_cast<VisibilityCheck*>(parameter);
        RECT common = {};

        if (IntersectRect(&common, &check.window, monitor) &&
            common.right - common.left >= 50 &&
            common.bottom - common.top >= 50)
        {
            check.visible = true;
        }

        return TRUE;
    }

    // どのモニターにも表示されていなければ、プライマリモニターへ戻す。
    void EnsureOnScreen()
    {
        VisibilityCheck check = {};
        GetWindowRect(m_window, &check.window);

        EnumDisplayMonitors(
            nullptr, nullptr, CheckMonitor,
            reinterpret_cast<LPARAM>(&check));

        if (check.visible)
            return;

        MONITORINFO info = {};
        info.cbSize = sizeof(info);

        if (!GetMonitorInfoW(
            MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &info))
        {
            return;
        }

        SetWindowPos(
            m_window, HWND_TOPMOST,
            info.rcWork.left + 40, info.rcWork.top + 40, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE);

        m_store.Save(m_settings);
    }

    // --------------------------------------------------------
    // トレイアイコン
    // --------------------------------------------------------

    void AddTrayIcon()
    {
        m_tray = {};
        m_tray.cbSize = sizeof(m_tray);
        m_tray.hWnd = m_window;
        m_tray.uID = 1;
        m_tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        m_tray.uCallbackMessage = WM_TRAY;
        m_tray.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wcscpy_s(m_tray.szTip, APP_NAME);

        Shell_NotifyIconW(NIM_ADD, &m_tray);
    }

    // --------------------------------------------------------
    // メニュー
    // --------------------------------------------------------

    HMENU CreateContextMenu() const
    {
        HMENU menu = CreatePopupMenu();

        if (!menu)
            return nullptr;

        HMENU colorMenu = CreatePopupMenu();
        AddPresets(colorMenu, TEXT_COLOR_PRESETS);
        AddSeparator(colorMenu);
        AddItem(colorMenu, CMD_TEXT_CUSTOM, L"カスタムカラーを選択...");
        AddItem(colorMenu, CMD_TEXT2_CUSTOM, L"文字色2を選択...");
        AddSubmenu(menu, colorMenu, L"文字色");

        HMENU strokeMenu = CreatePopupMenu();
        AddPresets(strokeMenu, STROKE_WIDTH_PRESETS, m_settings.strokeWidth);
        AddSeparator(strokeMenu);
        AddPresets(strokeMenu, STROKE_COLOR_PRESETS);
        AddItem(strokeMenu, CMD_STROKE_CUSTOM,
            L"輪郭のカスタムカラーを選択...");
        AddSubmenu(menu, strokeMenu, L"輪郭線");

        HMENU sizeMenu = CreatePopupMenu();
        AddPresets(sizeMenu, FONT_SIZE_PRESETS, m_settings.fontSize);
        AddSubmenu(menu, sizeMenu, L"サイズ");

        AddItem(menu, CMD_FONT, L"フォントを選択...");
        AddSeparator(menu);
        AddItem(menu, CMD_AUTOSTART, L"Windows起動時に実行",
            IsAutoStartEnabled());
        AddItem(menu, CMD_SHOW_SECONDS, L"秒を表示", m_settings.showSeconds);
        AddItem(menu, CMD_RESET, L"設定を初期状態に戻す");
        AddItem(menu, CMD_ABOUT, L"DesktopClock について");
        AddSeparator(menu);
        AddItem(menu, CMD_QUIT, L"時計を終了");

        return menu;
    }

    void ShowContextMenu()
    {
        HMENU menu = CreateContextMenu();

        if (!menu)
            return;

        POINT point = {};
        GetCursorPos(&point);

        // メニューの外をクリックしたときに閉じるために必要な手順
        SetForegroundWindow(m_window);
        TrackPopupMenu(
            menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN,
            point.x, point.y, 0, m_window, nullptr);
        PostMessageW(m_window, WM_NULL, 0, 0);

        DestroyMenu(menu);
    }

    void HandleCommand(UINT command)
    {
        if (ApplyPreset(TEXT_COLOR_PRESETS, command, m_settings.textColor) ||
            ApplyPreset(STROKE_COLOR_PRESETS, command, m_settings.strokeColor) ||
            ApplyPreset(STROKE_WIDTH_PRESETS, command, m_settings.strokeWidth) ||
            ApplyPreset(FONT_SIZE_PRESETS, command, m_settings.fontSize))
        {
            ApplySettings();
            return;
        }

        switch (command)
        {
        case CMD_TEXT_CUSTOM:
            PickColor(m_settings.textColor);
            break;

        case CMD_TEXT2_CUSTOM:
            PickColor(m_settings.textColor2);
            break;

        case CMD_STROKE_CUSTOM:
            PickColor(m_settings.strokeColor);
            break;

        case CMD_FONT:
            PickFont();
            break;

        case CMD_AUTOSTART:
            if (!SetAutoStart(!IsAutoStartEnabled()))
            {
                MessageBoxW(
                    m_window, L"自動起動の設定に失敗しました。",
                    APP_NAME, MB_OK | MB_ICONWARNING);
            }
            break;

        case CMD_SHOW_SECONDS:
            m_settings.showSeconds = !m_settings.showSeconds;
            ApplySettings();
            break;

        case CMD_RESET:
            m_settings = Settings();
            ApplySettings();
            break;

        case CMD_ABOUT:
            MessageBoxW(
                m_window,
                L"DesktopClock for Windows\n\n"
                L"Native Win32 / DirectWrite & Direct2D Desktop Clock",
                L"DesktopClock について",
                MB_OK | MB_ICONINFORMATION);
            break;

        case CMD_QUIT:
            PostMessageW(m_window, WM_CLOSE, 0, 0);
            break;
        }
    }

    // --------------------------------------------------------
    // 選択ダイアログ
    // --------------------------------------------------------

    void PickColor(ARGB& color)
    {
        CHOOSECOLORW dialog = {};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = m_window;
        dialog.rgbResult = ToColorRef(color);
        dialog.lpCustColors = m_customColors;
        dialog.Flags = CC_FULLOPEN | CC_RGBINIT;

        if (ChooseColorW(&dialog))
        {
            color = ToOpaqueArgb(dialog.rgbResult);
            ApplySettings();
        }
    }

    void PickFont()
    {
        LOGFONTW logFont = {};
        logFont.lfHeight = -MulDiv(
            static_cast<int>(std::round(m_settings.fontSize * 10.0f)),
            GetWindowDpi(m_window), 720);
        logFont.lfWeight = m_settings.fontWeight;
        logFont.lfItalic = m_settings.italic;
        logFont.lfCharSet = DEFAULT_CHARSET;
        wcsncpy_s(
            logFont.lfFaceName, m_settings.fontName.c_str(), _TRUNCATE);

        CHOOSEFONTW dialog = {};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = m_window;
        dialog.lpLogFont = &logFont;
        dialog.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;

        if (!ChooseFontW(&dialog))
            return;

        if (logFont.lfFaceName[0] != L'\0')
            m_settings.fontName = logFont.lfFaceName;

        m_settings.fontSize = std::clamp(
            dialog.iPointSize / 10.0f, MIN_FONT_SIZE, MAX_FONT_SIZE);
        m_settings.fontWeight = NormalizeFontWeight(logFont.lfWeight);
        m_settings.italic = logFont.lfItalic != FALSE;

        ApplySettings();
    }

    // --------------------------------------------------------
    // メッセージ処理
    // --------------------------------------------------------

    static LRESULT CALLBACK WindowProc(
        HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            const auto* create =
                reinterpret_cast<const CREATESTRUCTW*>(lParam);
            auto* created =
                static_cast<DesktopClockApp*>(create->lpCreateParams);

            created->m_window = window;
            SetWindowLongPtrW(
                window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }

        auto* const app = reinterpret_cast<DesktopClockApp*>(
            GetWindowLongPtrW(window, GWLP_USERDATA));

        return app
            ? app->HandleMessage(message, wParam, lParam)
            : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
    {
        // エクスプローラーが再起動したらトレイアイコンを登録し直す。
        if (message == m_taskbarCreated && m_taskbarCreated != 0)
        {
            AddTrayIcon();
            return 0;
        }

        switch (message)
        {
        case WM_LBUTTONDOWN:
            BeginDrag();
            return 0;

        case WM_LBUTTONUP:
            if (m_dragging)
                ReleaseCapture();   // WM_CAPTURECHANGED で終了処理をする
            return 0;

        case WM_CAPTURECHANGED:
            EndDrag();
            return 0;

        case WM_MOUSEMOVE:
            if (m_dragging)
                Drag();
            else
                ShowDatePopup();
            return 0;

        case WM_RBUTTONUP:
            ShowContextMenu();
            return 0;

        case WM_MOVE:
        {
            RECT rect = {};
            GetWindowRect(m_window, &rect);
            m_settings.x = rect.left;
            m_settings.y = rect.top;
            m_popup.Follow(m_window, m_renderer);
            return 0;
        }

        case WM_TIMER:
            if (wParam == CLOCK_TIMER_ID)
                Tick();
            else if (wParam == POPUP_TRACK_TIMER_ID)
                TrackCursor();
            return 0;

        case WM_TIMECHANGE:
            Tick();
            return 0;

        case WM_POWERBROADCAST:
            if (wParam == PBT_APMRESUMEAUTOMATIC)
                Tick();
            return TRUE;

        case WM_DISPLAYCHANGE:
            EnsureOnScreen();
            Render();
            return 0;

        case WM_DPICHANGED:
        {
            const RECT& rect = *reinterpret_cast<const RECT*>(lParam);

            SetWindowPos(
                m_window, HWND_TOPMOST,
                rect.left, rect.top,
                rect.right - rect.left, rect.bottom - rect.top,
                SWP_NOACTIVATE);
            Render();

            if (m_popup.IsVisible())
            {
                SYSTEMTIME now = {};
                GetLocalTime(&now);
                m_popup.Show(m_window, m_renderer, now);
            }

            return 0;
        }

        case WM_TRAY:
            if (LOWORD(lParam) == WM_RBUTTONUP ||
                LOWORD(lParam) == WM_CONTEXTMENU ||
                LOWORD(lParam) == WM_LBUTTONDBLCLK)
            {
                ShowContextMenu();
            }
            return 0;

        case WM_COMMAND:
            HandleCommand(LOWORD(wParam));
            return 0;

        case WM_DESTROY:
            KillTimer(m_window, CLOCK_TIMER_ID);
            HideDatePopup();
            Shell_NotifyIconW(NIM_DELETE, &m_tray);
            m_store.Save(m_settings);
            PostQuitMessage(0);
            return 0;
        }

        return DefWindowProcW(m_window, message, wParam, lParam);
    }

    // 宣言順に初期化され、逆順に破棄される。
    HINSTANCE m_instance;
    SettingsStore m_store;
    Settings m_settings;

    GraphicsFactories m_factories;
    ClockRenderer m_renderer;
    DatePopup m_popup;

    HWND m_window = nullptr;
    NOTIFYICONDATAW m_tray = {};
    const UINT m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    bool m_dragging = false;
    POINT m_dragOffset = {};
    COLORREF m_customColors[16] = {};
};

} // namespace

// ============================================================
// エントリポイント
// ============================================================

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const ComScope com;

    return DesktopClockApp(instance).Run();
}
