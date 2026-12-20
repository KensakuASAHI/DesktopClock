
//#define UNICODE
//#define _UNICODE
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <gdiplus.h>

#include <string>
#include <cmath>
#include <algorithm>
#include <memory>
#include <cstdlib>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

using namespace Gdiplus;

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

// ============================================================
// Global variables
// ============================================================

HINSTANCE g_instance = nullptr;
HWND g_window = nullptr;

ULONG_PTR g_gdiplusToken = 0;

bool g_dragging = false;
POINT g_dragOffset = {};

Settings g_settings;

NOTIFYICONDATAW g_tray = {};

std::wstring g_iniPath;
std::wstring g_lastTime;

// ============================================================
// Utility
// ============================================================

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
    if (!g_window)
        return;

    std::wstring time = GetCurrentTimeString();

    // --------------------------------------------------------
    // Font
    // --------------------------------------------------------

    std::unique_ptr<FontFamily> family(
        new FontFamily(g_settings.fontName.c_str()));

    if (family->GetLastStatus() != Ok)
    {
        family.reset(
            new FontFamily(L"Consolas"));
    }

    GraphicsPath path;

    StringFormat format;

    format.SetAlignment(StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentNear);

    // --------------------------------------------------------
    // Text layout
    // --------------------------------------------------------

    REAL margin =
        g_settings.strokeWidth * 2.0f + 12.0f;

    RectF layout(
        margin,
        margin,
        2000.0f,
        200.0f);

    INT fontStyle = FontStyleRegular;

    if (g_settings.fontWeight >= FW_BOLD)
    {
        fontStyle |= FontStyleBold;
    }

    if (g_settings.italic)
    {
        fontStyle |= FontStyleItalic;
    }

    if (!family->IsStyleAvailable(fontStyle))
    {
        fontStyle = FontStyleRegular;

        if (g_settings.italic)
            fontStyle |= FontStyleItalic;

        if (!family->IsStyleAvailable(fontStyle))
        {
            fontStyle = FontStyleRegular;
        }
    }

    Status status = path.AddString(
        time.c_str(),
        -1,
        family.get(),
        fontStyle,
        g_settings.fontSize,
        layout,
        &format);

    if (status != Ok)
        return;

    RectF bounds;

    path.GetBounds(&bounds);

    int width = (int)ceil(
        bounds.Width + margin * 2.0f + 8.0f);

    int height = (int)ceil(
        bounds.Height + margin * 2.0f + 8.0f);

    width = std::max(width, 100);
    height = std::max(height, 50);

    // --------------------------------------------------------
    // Move text path
    // --------------------------------------------------------

    Matrix transform;

    transform.Translate(
        margin - bounds.X,
        margin - bounds.Y);

    path.Transform(&transform);

    // --------------------------------------------------------
    // Create memory bitmap
    // --------------------------------------------------------

    HDC screenDC = GetDC(nullptr);

    HDC memoryDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bitmapInfo = {};

    bitmapInfo.bmiHeader.biSize =
        sizeof(BITMAPINFOHEADER);

    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* pixels = nullptr;

    HBITMAP bitmap = CreateDIBSection(
        screenDC,
        &bitmapInfo,
        DIB_RGB_COLORS,
        &pixels,
        nullptr,
        0);

    if (!bitmap || !pixels)
    {
        if (bitmap)
            DeleteObject(bitmap);

        DeleteDC(memoryDC);
        ReleaseDC(nullptr, screenDC);

        return;
    }

    HBITMAP oldBitmap =
        (HBITMAP)SelectObject(memoryDC, bitmap);

    // Transparent background.
    ZeroMemory(
        pixels,
        width * height * 4);

    // --------------------------------------------------------
    // GDI+ drawing
    // --------------------------------------------------------

    {
        Graphics graphics(memoryDC);

        graphics.SetSmoothingMode(
            SmoothingModeAntiAlias);

        graphics.SetTextRenderingHint(
            TextRenderingHintAntiAliasGridFit);

        graphics.SetCompositingMode(
            CompositingModeSourceOver);

        // ----------------------------------------------------
        // Shadow
        // ----------------------------------------------------

        Matrix shadowTransform;

        shadowTransform.Translate(0.0f, 2.0f);

        path.Transform(&shadowTransform);

        if (g_settings.strokeWidth > 0.0f)
        {
            Pen shadowPen(
                Color(110, 0, 0, 0),
                g_settings.strokeWidth + 2.0f);

            shadowPen.SetLineJoin(LineJoinRound);

            graphics.DrawPath(
                &shadowPen,
                &path);
        }

        SolidBrush shadowBrush(
            Color(110, 0, 0, 0));

        graphics.FillPath(
            &shadowBrush,
            &path);

        // Restore original position.
        Matrix restoreTransform;

        restoreTransform.Translate(0.0f, -2.0f);

        path.Transform(&restoreTransform);

        // ----------------------------------------------------
        // Outline
        // ----------------------------------------------------

        if (g_settings.strokeWidth > 0.0f)
        {
            Pen strokePen(
                g_settings.strokeColor,
                g_settings.strokeWidth);

            strokePen.SetLineJoin(LineJoinRound);

            graphics.DrawPath(
                &strokePen,
                &path);
        }

        // ----------------------------------------------------
        // Text
        // ----------------------------------------------------

        SolidBrush textBrush(
            g_settings.textColor);

        graphics.FillPath(
            &textBrush,
            &path);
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

    UpdateLayeredWindow(
        g_window,
        screenDC,
        &destination,
        &size,
        memoryDC,
        &source,
        0,
        &blend,
        ULW_ALPHA);

    // --------------------------------------------------------
    // Window position and size
    // --------------------------------------------------------

    SetWindowPos(
        g_window,
        HWND_TOPMOST,
        g_settings.x,
        g_settings.y,
        width,
        height,
        SWP_NOACTIVATE |
        SWP_SHOWWINDOW);

    // --------------------------------------------------------
    // Cleanup
    // --------------------------------------------------------

    SelectObject(memoryDC, oldBitmap);

    DeleteObject(bitmap);

    DeleteDC(memoryDC);

    ReleaseDC(nullptr, screenDC);

    g_lastTime = time;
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
        break;

    case CMD_STROKE_THIN:
        g_settings.strokeWidth = 1.5f;
        break;

    case CMD_STROKE_NORMAL:
        g_settings.strokeWidth = 3.0f;
        break;

    case CMD_STROKE_THICK:
        g_settings.strokeWidth = 5.0f;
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
        break;

    case CMD_SIZE_MEDIUM:
        g_settings.fontSize = 64;
        break;

    case CMD_SIZE_LARGE:
        g_settings.fontSize = 96;
        break;

    // --------------------------------------------------------
    // Font selection
    // --------------------------------------------------------

    case CMD_FONT:
        ChooseFontDialog();
        return;


    case CMD_FONT_ITALIC:
        g_settings.italic = !g_settings.italic;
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
    // Initialize GDI+
    // --------------------------------------------------------

    GdiplusStartupInput gdiplusInput;

    if (GdiplusStartup(
        &g_gdiplusToken,
        &gdiplusInput,
        nullptr) != Ok)
    {
        MessageBoxW(
            nullptr,
            L"GDI+ の初期化に失敗しました。",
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
