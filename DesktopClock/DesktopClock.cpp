/**
 * Desktop Clock
 * A simple desktop clock application for Windows (Win32).
 * Programming by ChatGPT
 *
 * This code creates a transparent, always-on-top window that displays the current time in a large font.
 * The window is draggable and can be closed by pressing the ESC key.
 */

//#define UNICODE
//#define _UNICODE

/**
 * Desktop Clock
 * Windows Win32 API
 */

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cwchar>

#pragma comment(lib, "User32.lib")
#pragma comment(lib, "Gdi32.lib")
#pragma comment(lib, "Comdlg32.lib")

// ========================================
// 定数
// ========================================

constexpr COLORREF TRANSPARENT_COLOR = RGB(0, 0, 0);

constexpr int WINDOW_WIDTH = 650;
constexpr int WINDOW_HEIGHT = 180;

constexpr UINT TIMER_ID = 1;

// メニューID
constexpr UINT ID_MENU_SETTINGS = 1001;
constexpr UINT ID_MENU_EXIT = 1002;

// 設定画面コントロールID
constexpr int ID_TEXT_COLOR = 2001;
constexpr int ID_OUTLINE_COLOR = 2002;
constexpr int ID_OUTLINE_SIZE = 2003;
constexpr int ID_FONT_SIZE = 2004;
constexpr int ID_FONT_NAME = 2005;
constexpr int ID_OK = 2006;
constexpr int ID_CANCEL = 2007;

// ========================================
// グローバル変数
// ========================================

// 時計の表示設定
COLORREF g_textColor = RGB(0, 255, 255);
COLORREF g_outlineColor = RGB(0, 0, 255);

int g_outlineSize = 2;
int g_fontSize = 100;

std::wstring g_fontName = L"Segoe UI";

HFONT g_hFont = nullptr;

int g_textOffsetY = 0;
int g_textOffsetX = 0;

HWND g_hSettings = nullptr;

HFONT g_hDialogFont = nullptr;

std::wstring g_iniPath;

// 設定変更前の状態
struct ClockSettings
{
    COLORREF textColor;
    COLORREF outlineColor;
    int outlineSize;
    int fontSize;
    std::wstring fontName;
};

ClockSettings g_originalSettings;

// 色選択用
COLORREF g_customColors[16] = {};

HWND g_hClockWindow = nullptr;

// ========================================
// フォント作成
// ========================================

void UpdateFont()
{
    if (g_hFont)
    {
        DeleteObject(g_hFont);
        g_hFont = nullptr;
    }

    g_hFont = CreateFontW(
        -g_fontSize,
        0,
        0,
        0,
        FW_BOLD,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        g_fontName.c_str()
    );
}

// ========================================
// ウィンドウサイズ自動調整
// ========================================


void AdjustWindowSize(HWND hwnd)
{
    if (!g_hFont || !IsWindow(hwnd))
        return;

    HDC hdc = GetDC(hwnd);

    HFONT oldFont =
        (HFONT)SelectObject(hdc, g_hFont);

    SetBkMode(hdc, TRANSPARENT);

    const wchar_t* sample = L"88:88:88";

    SIZE textSize = {};

    GetTextExtentPoint32W(
        hdc,
        sample,
        (int)wcslen(sample),
        &textSize
    );

    TEXTMETRICW tm = {};
    GetTextMetricsW(hdc, &tm);

    // 文字の輪郭取得
    BeginPath(hdc);

    TextOutW(
        hdc,
        0,
        0,
        sample,
        (int)wcslen(sample)
    );

    EndPath(hdc);

    POINT points[4096];
    BYTE types[4096];

    int count = GetPath(
        hdc,
        points,
        types,
        4096
    );

    int inkLeft = 0;
    int inkTop = 0;
    int inkRight = 0;
    int inkBottom = 0;

    bool pathValid = (count > 0);

    if (pathValid)
    {
        inkLeft = points[0].x;
        inkRight = points[0].x;
        inkTop = points[0].y;
        inkBottom = points[0].y;

        for (int i = 1; i < count; i++)
        {
            inkLeft = min(inkLeft, points[i].x);
            inkRight = max(inkRight, points[i].x);
            inkTop = min(inkTop, points[i].y);
            inkBottom = max(inkBottom, points[i].y);
        }
    }

    AbortPath(hdc);

    SelectObject(hdc, oldFont);
    ReleaseDC(hwnd, hdc);

    constexpr int PADDING_X = 3;
    constexpr int PADDING_Y = 3;

    int outline = g_outlineSize;

    int clientWidth;
    int clientHeight;

    if (pathValid)
    {
        // 輪郭取得に成功した場合
        int inkWidth = inkRight - inkLeft;
        int inkHeight = inkBottom - inkTop;

        clientWidth =
            inkWidth + outline * 2 + PADDING_X * 2;

        clientHeight =
            inkHeight + outline * 2 + PADDING_Y * 2;

        g_textOffsetX =
            PADDING_X + outline - inkLeft;

        g_textOffsetY =
            PADDING_Y + outline - inkTop;
    }
    else
    {
        // 輪郭取得に失敗した場合
        // 通常のフォントメトリクスを使用

        clientWidth =
            textSize.cx + outline * 2 + PADDING_X * 2;

        clientHeight =
            tm.tmHeight + outline * 2 + PADDING_Y * 2;

        g_textOffsetX =
            PADDING_X + outline;

        g_textOffsetY =
            PADDING_Y + outline;
    }

    // ウィンドウ枠を考慮
    DWORD style = (DWORD)GetWindowLongPtrW(
        hwnd, GWL_STYLE
    );

    DWORD exStyle = (DWORD)GetWindowLongPtrW(
        hwnd, GWL_EXSTYLE
    );

    RECT windowRect = {
        0, 0, clientWidth, clientHeight
    };

    AdjustWindowRectEx(
        &windowRect,
        style,
        FALSE,
        exStyle
    );

    int windowWidth =
        windowRect.right - windowRect.left;

    int windowHeight =
        windowRect.bottom - windowRect.top;

    RECT currentRect;
    GetWindowRect(hwnd, &currentRect);

    SetWindowPos(
        hwnd,
        nullptr,
        currentRect.left,
        currentRect.top,
        windowWidth,
        windowHeight,
        SWP_NOACTIVATE | SWP_NOZORDER
    );

    InvalidateRect(hwnd, nullptr, FALSE);
}


// ========================================
// 設定保存
// ========================================

void SaveSettings()
{
    wchar_t buffer[32];

    swprintf_s(buffer, L"%u", g_textColor);
    WritePrivateProfileStringW(
        L"Settings", L"TextColor",
        buffer, g_iniPath.c_str()
    );

    swprintf_s(buffer, L"%u", g_outlineColor);
    WritePrivateProfileStringW(
        L"Settings", L"OutlineColor",
        buffer, g_iniPath.c_str()
    );

    swprintf_s(buffer, L"%d", g_outlineSize);
    WritePrivateProfileStringW(
        L"Settings", L"OutlineSize",
        buffer, g_iniPath.c_str()
    );

    swprintf_s(buffer, L"%d", g_fontSize);
    WritePrivateProfileStringW(
        L"Settings", L"FontSize",
        buffer, g_iniPath.c_str()
    );

    WritePrivateProfileStringW(
        L"Settings",
        L"FontName",
        g_fontName.c_str(),
        g_iniPath.c_str()
    );
}

// ========================================
// 設定読み込み
// ========================================

void LoadSettings()
{
    g_textColor = GetPrivateProfileIntW(
        L"Settings",
        L"TextColor",
        RGB(0, 255, 255),
        g_iniPath.c_str()
    );

    g_outlineColor = GetPrivateProfileIntW(
        L"Settings",
        L"OutlineColor",
        RGB(0, 0, 255),
        g_iniPath.c_str()
    );

    g_outlineSize = GetPrivateProfileIntW(
        L"Settings",
        L"OutlineSize",
        2,
        g_iniPath.c_str()
    );

    g_fontSize = GetPrivateProfileIntW(
        L"Settings",
        L"FontSize",
        100,
        g_iniPath.c_str()
    );

    g_outlineSize = max(0, min(10, g_outlineSize));
    g_fontSize = max(20, min(200, g_fontSize));

    wchar_t fontName[256];

    GetPrivateProfileStringW(
        L"Settings",
        L"FontName",
        L"Segoe UI",
        fontName,
        256,
        g_iniPath.c_str()
    );

    g_fontName = fontName;

    UpdateFont();
}

// ========================================
// 時計の描画
// ========================================

void DrawClock(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);

    int width = rc.right;
    int height = rc.bottom;

    HDC memDC = CreateCompatibleDC(hdc);

    HBITMAP memBitmap =
        CreateCompatibleBitmap(hdc, width, height);

    HBITMAP oldBitmap =
        (HBITMAP)SelectObject(memDC, memBitmap);

    HBRUSH hBrush =
        CreateSolidBrush(TRANSPARENT_COLOR);

    FillRect(memDC, &rc, hBrush);

    DeleteObject(hBrush);

    // 現在時刻
    SYSTEMTIME st;
    GetLocalTime(&st);

    wchar_t timeText[32];

    swprintf_s(
        timeText,
        L"%02d:%02d:%02d",
        st.wHour,
        st.wMinute,
        st.wSecond
    );

    SetBkMode(memDC, TRANSPARENT);

    HFONT oldFont =
        (HFONT)SelectObject(memDC, g_hFont);

    SIZE textSize;

    GetTextExtentPoint32W(
        memDC,
        timeText,
        (int)wcslen(timeText),
        &textSize
    );

    int x = g_textOffsetX;
    int y = g_textOffsetY;

    // 輪郭線
    SetTextColor(memDC, g_outlineColor);

    for (int dx = -g_outlineSize;
         dx <= g_outlineSize; dx++)
    {
        for (int dy = -g_outlineSize;
             dy <= g_outlineSize; dy++)
        {
            if (dx == 0 && dy == 0)
                continue;

            // 円形に近い輪郭線
            if (dx * dx + dy * dy >
                g_outlineSize * g_outlineSize + 1)
                continue;

            TextOutW(
                memDC,
                x + dx,
                y + dy,
                timeText,
                (int)wcslen(timeText)
            );
        }
    }

    // 文字本体
    SetTextColor(memDC, g_textColor);

    TextOutW(
        memDC,
        x,
        y,
        timeText,
        (int)wcslen(timeText)
    );

    SelectObject(memDC, oldFont);

    // 画面転送
    BitBlt(
        hdc,
        0,
        0,
        width,
        height,
        memDC,
        0,
        0,
        SRCCOPY
    );

    SelectObject(memDC, oldBitmap);

    DeleteObject(memBitmap);
    DeleteDC(memDC);

    EndPaint(hwnd, &ps);
}

// ========================================
// コントロール作成
// ========================================

HWND AddControl(
    HWND parent,
    const wchar_t* className,
    const wchar_t* text,
    DWORD style,
    int x,
    int y,
    int width,
    int height,
    int id)
{
    HWND control = CreateWindowExW(
        0,
        className,
        text,
        WS_CHILD | WS_VISIBLE | style,
        x, y, width, height,
        parent,
        (HMENU)(INT_PTR)id,
        GetModuleHandleW(nullptr),
        nullptr
    );

    // Windows標準フォントを適用
    if (control && g_hDialogFont)
    {
        // フォント選択コンボボックスには適用しない
        if (id != ID_FONT_NAME)
        {
            SendMessageW(
                control,
                WM_SETFONT,
                (WPARAM)g_hDialogFont,
                TRUE
            );
        }
    }

    return control;
}

// ========================================
// フォント一覧取得
// ========================================
// フォント一覧取得用コールバック
int CALLBACK EnumFontProc(
    const LOGFONTW* lf,
    const TEXTMETRICW*,
    DWORD,
    LPARAM lParam)
{
    auto* fonts =
        reinterpret_cast<std::vector<std::wstring>*>(lParam);

    std::wstring name = lf->lfFaceName;

    if (std::find(fonts->begin(), fonts->end(), name)
        == fonts->end())
    {
        fonts->push_back(name);
    }

    return 1;
}

// フォント一覧を昇順に登録
void LoadFontList(HWND combo)
{
    std::vector<std::wstring> fonts;

    HDC hdc = GetDC(nullptr);

    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;

    EnumFontFamiliesExW(
        hdc,
        &lf,
        (FONTENUMPROC)EnumFontProc,
        (LPARAM)&fonts,
        0
    );

    ReleaseDC(nullptr, hdc);

    // フォント名を昇順にソート（大文字・小文字を区別しない）
    std::sort(
        fonts.begin(),
        fonts.end(),
        [](const std::wstring& a, const std::wstring& b)
        {
            return CompareStringOrdinal(
                a.c_str(), -1,
                b.c_str(), -1,
                TRUE
            ) == CSTR_LESS_THAN;
        }
    );

    // コンボボックスに登録
    for (const auto& name : fonts)
    {
        SendMessageW(
            combo,
            CB_ADDSTRING,
            0,
            (LPARAM)name.c_str()
        );
    }

    // 現在のフォントを選択
    int index = (int)SendMessageW(
        combo,
        CB_FINDSTRINGEXACT,
        (WPARAM)-1,
        (LPARAM)g_fontName.c_str()
    );

    if (index != CB_ERR)
    {
        SendMessageW(
            combo,
            CB_SETCURSEL,
            index,
            0
        );
    }
}

// ========================================
// 色選択ダイアログ
// ========================================

void SelectColor(HWND hwnd, COLORREF& color)
{
    CHOOSECOLORW cc = {};

    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.rgbResult = color;
    cc.lpCustColors = g_customColors;

    cc.Flags = CC_FULLOPEN | CC_RGBINIT;

    if (ChooseColorW(&cc))
    {
        color = cc.rgbResult;
    }
}

// ========================================
// 設定画面の初期化
// ========================================

void CreateSettingsControls(HWND hwnd)
{
    AddControl(
        hwnd, L"STATIC", L"文字色",
        0, 25, 25, 150, 25, 0
    );

    AddControl(
        hwnd, L"BUTTON", L"色を選択",
        BS_PUSHBUTTON, 190, 20, 130, 30,
        ID_TEXT_COLOR
    );

    AddControl(
        hwnd, L"STATIC", L"輪郭線の色",
        0, 25, 70, 150, 25, 0
    );

    AddControl(
        hwnd, L"BUTTON", L"色を選択",
        BS_PUSHBUTTON, 190, 65, 130, 30,
        ID_OUTLINE_COLOR
    );

    AddControl(
        hwnd, L"STATIC", L"輪郭線の太さ (0～10)",
        0, 25, 115, 180, 25, 0
    );

    wchar_t buffer[32];

    swprintf_s(buffer, L"%d", g_outlineSize);

    AddControl(
        hwnd, L"EDIT", buffer,
        WS_BORDER | ES_NUMBER,
        220, 110, 100, 25,
        ID_OUTLINE_SIZE
    );

    AddControl(
        hwnd, L"STATIC", L"文字の大きさ (20～200)",
        0, 25, 155, 180, 25, 0
    );

    swprintf_s(buffer, L"%d", g_fontSize);

    AddControl(
        hwnd, L"EDIT", buffer,
        WS_BORDER | ES_NUMBER,
        220, 150, 100, 25,
        ID_FONT_SIZE
    );

    AddControl(
        hwnd, L"STATIC", L"フォント",
        0, 25, 195, 150, 25, 0
    );

    HWND combo = AddControl(
        hwnd, L"COMBOBOX", L"",
        CBS_DROPDOWNLIST |
        CBS_OWNERDRAWFIXED |
        CBS_HASSTRINGS |
        WS_VSCROLL,
        190, 190, 300, 300,
        ID_FONT_NAME
    );

    SendMessageW(combo, CB_SETITEMHEIGHT, (WPARAM)-1, 30);
    SendMessageW(combo, CB_SETITEMHEIGHT, 0, 30);

    LoadFontList(combo);

    AddControl(
        hwnd, L"BUTTON", L"OK",
        BS_DEFPUSHBUTTON,
        290, 260, 90, 32,
        ID_OK
    );

    AddControl(
        hwnd, L"BUTTON", L"キャンセル",
        BS_PUSHBUTTON,
        390, 260, 100, 32,
        ID_CANCEL
    );
}

// ========================================
// 設定画面プロシージャ
// ========================================

LRESULT CALLBACK SettingsProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        // Windows標準のGUIフォントを取得
        NONCLIENTMETRICSW ncm = {};
        ncm.cbSize = sizeof(ncm);

        if (SystemParametersInfoW(
            SPI_GETNONCLIENTMETRICS,
            sizeof(ncm),
            &ncm,
            0))
        {
            g_hDialogFont = CreateFontIndirectW(
                &ncm.lfMessageFont
            );
        }

        CreateSettingsControls(hwnd);

        return 0;
    }

    case WM_MEASUREITEM:
    {
        LPMEASUREITEMSTRUCT mis =
            (LPMEASUREITEMSTRUCT)lParam;

        if (mis->CtlID == ID_FONT_NAME)
        {
            mis->itemHeight = 30;
            return TRUE;
        }

        break;
    }

    case WM_DRAWITEM:
    {
        LPDRAWITEMSTRUCT dis =
            (LPDRAWITEMSTRUCT)lParam;

        if (dis->CtlID != ID_FONT_NAME)
            break;

        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;

        // 背景色
        bool selected =
            (dis->itemState & ODS_SELECTED) != 0;

        COLORREF bg = selected
            ? GetSysColor(COLOR_HIGHLIGHT)
            : GetSysColor(COLOR_WINDOW);

        COLORREF fg = selected
            ? GetSysColor(COLOR_HIGHLIGHTTEXT)
            : GetSysColor(COLOR_WINDOWTEXT);

        HBRUSH brush = CreateSolidBrush(bg);
        FillRect(hdc, &rc, brush);
        DeleteObject(brush);

        // 項目番号を取得
        int index = (int)dis->itemID;

        if (index == -1)
        {
            index = (int)SendMessageW(
                dis->hwndItem,
                CB_GETCURSEL,
                0,
                0
            );
        }

        wchar_t name[256] = {};

        if (index != CB_ERR)
        {
            SendMessageW(
                dis->hwndItem,
                CB_GETLBTEXT,
                index,
                (LPARAM)name
            );
        }

        if (name[0] != L'\0')
        {
            // 各フォント自身で描画
            HFONT font = CreateFontW(
                -18,
                0,
                0,
                0,
                FW_NORMAL,
                FALSE,
                FALSE,
                FALSE,
                DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE,
                name
            );

            HFONT oldFont =
                (HFONT)SelectObject(hdc, font);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, fg);

            RECT textRc = rc;
            textRc.left += 8;

            DrawTextW(
                hdc,
                name,
                -1,
                &textRc,
                DT_SINGLELINE |
                DT_VCENTER |
                DT_NOPREFIX
            );

            SelectObject(hdc, oldFont);
            DeleteObject(font);
        }

        if (dis->itemState & ODS_FOCUS)
            DrawFocusRect(hdc, &rc);

        return TRUE;
    }

    case WM_COMMAND:
    {
        int id = LOWORD(wParam);

        switch (id)
        {
        case ID_TEXT_COLOR:
            SelectColor(hwnd, g_textColor);
            return 0;

        case ID_OUTLINE_COLOR:
            SelectColor(hwnd, g_outlineColor);
            return 0;

        case ID_OK:
        {
            wchar_t buffer[64];

            GetWindowTextW(
                GetDlgItem(hwnd, ID_OUTLINE_SIZE),
                buffer,
                64
            );

            int outline = _wtoi(buffer);

            GetWindowTextW(
                GetDlgItem(hwnd, ID_FONT_SIZE),
                buffer,
                64
            );

            int fontSize = _wtoi(buffer);

            // 入力チェック
            if (outline < 0 || outline > 10 ||
                fontSize < 20 || fontSize > 200)
            {
                MessageBoxW(
                    hwnd,
                    L"輪郭線の太さは0～10、"
                    L"文字の大きさは20～200で指定してください。",
                    L"設定エラー",
                    MB_ICONWARNING
                );

                return 0;
            }

            g_outlineSize = outline;
            g_fontSize = fontSize;

            wchar_t fontName[256] = {};

            GetWindowTextW(
                GetDlgItem(hwnd, ID_FONT_NAME),
                fontName,
                256
            );

            if (wcslen(fontName) > 0)
                g_fontName = fontName;

            UpdateFont();

            SaveSettings();

            // 時計ウィンドウのサイズを変更
            if (g_hClockWindow &&
                IsWindow(g_hClockWindow))
            {
                AdjustWindowSize(g_hClockWindow);

                // 再描画を確実に実行
                RedrawWindow(
                    g_hClockWindow,
                    nullptr,
                    nullptr,
                    RDW_INVALIDATE |
                    RDW_UPDATENOW |
                    RDW_ERASE
                );
            }

            // 設定画面を閉じる
            DestroyWindow(hwnd);

            return 0;
        }

        case ID_CANCEL:
        {
            // 変更前の設定に戻す
            g_textColor = g_originalSettings.textColor;
            g_outlineColor = g_originalSettings.outlineColor;
            g_outlineSize = g_originalSettings.outlineSize;
            g_fontSize = g_originalSettings.fontSize;
            g_fontName = g_originalSettings.fontName;

            UpdateFont();

            InvalidateRect(
                GetParent(hwnd),
                nullptr,
                FALSE
            );

            DestroyWindow(hwnd);

            return 0;
        }
        }

        break;
    }

    case WM_CLOSE:
    {
        // キャンセルと同じ動作
        SendMessageW(
            hwnd,
            WM_COMMAND,
            ID_CANCEL,
            0
        );

        return 0;
    }

    case WM_DESTROY:
    {
        if (g_hDialogFont)
        {
            DeleteObject(g_hDialogFont);
            g_hDialogFont = nullptr;
        }

        g_hSettings = nullptr;

        return 0;
    }
    }

    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}

// ========================================
// 設定画面を開く
// ========================================

void OpenSettings(HWND hwnd)
{
    if (g_hSettings)
    {
        SetForegroundWindow(g_hSettings);
        return;
    }

    // 現在の設定を保存
    g_originalSettings.textColor = g_textColor;
    g_originalSettings.outlineColor = g_outlineColor;
    g_originalSettings.outlineSize = g_outlineSize;
    g_originalSettings.fontSize = g_fontSize;
    g_originalSettings.fontName = g_fontName;

    g_hSettings = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        L"DesktopClockSettings",
        L"Desktop Clock - 設定",

        WS_CAPTION |
        WS_SYSMENU |
        WS_VISIBLE,

        CW_USEDEFAULT,
        CW_USEDEFAULT,
        530,
        350,

        hwnd,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr
    );

    if (g_hSettings)
    {
        SetForegroundWindow(g_hSettings);
    }
}

// ========================================
// 右クリックメニュー
// ========================================

void ShowContextMenu(HWND hwnd, int x, int y)
{
    HMENU menu = CreatePopupMenu();

    AppendMenuW(
        menu,
        MF_STRING,
        ID_MENU_SETTINGS,
        L"設定"
    );

    AppendMenuW(
        menu,
        MF_SEPARATOR,
        0,
        nullptr
    );

    AppendMenuW(
        menu,
        MF_STRING,
        ID_MENU_EXIT,
        L"終了"
    );

    // 右クリック位置が画面外でも正しく表示
    SetForegroundWindow(hwnd);

    TrackPopupMenu(
        menu,
        TPM_RIGHTBUTTON |
        TPM_LEFTALIGN |
        TPM_TOPALIGN,
        x,
        y,
        0,
        hwnd,
        nullptr
    );

    DestroyMenu(menu);

    // TrackPopupMenuのメニュー終了処理
    PostMessageW(hwnd, WM_NULL, 0, 0);
}

// ========================================
// ウィンドウプロシージャ
// ========================================

LRESULT CALLBACK WndProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        UpdateFont();

        SetTimer(
            hwnd,
            TIMER_ID,
            1000,
            nullptr
        );

        return 0;
    }

    case WM_TIMER:
    {
        if (wParam == TIMER_ID)
        {
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        return 0;
    }

    case WM_PAINT:
    {
        DrawClock(hwnd);
        return 0;
    }

    case WM_ERASEBKGND:
    {
        return 1;
    }

    case WM_RBUTTONUP:
    {
        POINT pt = {
            GET_X_LPARAM(lParam),
            GET_Y_LPARAM(lParam)
        };

        ClientToScreen(hwnd, &pt);

        ShowContextMenu(
            hwnd,
            pt.x,
            pt.y
        );

        return 0;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case ID_MENU_SETTINGS:
        {
            OpenSettings(hwnd);
            return 0;
        }

        case ID_MENU_EXIT:
        {
            DestroyWindow(hwnd);
            return 0;
        }
        }

        break;
    }

    case WM_LBUTTONDOWN:
    {
        ReleaseCapture();

        SendMessageW(
            hwnd,
            WM_NCLBUTTONDOWN,
            HTCAPTION,
            0
        );

        return 0;
    }

    case WM_KEYDOWN:
    {
        if (wParam == VK_ESCAPE)
        {
            DestroyWindow(hwnd);
        }

        return 0;
    }

    case WM_DESTROY:
    {
        KillTimer(hwnd, TIMER_ID);

        if (g_hSettings)
        {
            DestroyWindow(g_hSettings);
        }

        if (g_hFont)
        {
            DeleteObject(g_hFont);
            g_hFont = nullptr;
        }

        PostQuitMessage(0);

        return 0;
    }
    }

    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}

// ========================================
// アプリケーションエントリーポイント
// ========================================

int WINAPI wWinMain(
    HINSTANCE hInstance,
    HINSTANCE,
    PWSTR,
    int nCmdShow)
{
    SetProcessDPIAware();

    // INIファイルの保存先
    wchar_t exePath[MAX_PATH];

    GetModuleFileNameW(
        nullptr,
        exePath,
        MAX_PATH
    );

    g_iniPath = exePath;

    size_t pos = g_iniPath.find_last_of(L"\\/");

    if (pos != std::wstring::npos)
    {
        g_iniPath = g_iniPath.substr(0, pos + 1);
    }

    g_iniPath += L"DesktopClock.ini";

    // 設定読み込み
    LoadSettings();

    const wchar_t CLASS_NAME[] =
        L"DesktopClockClass";

    // 時計ウィンドウクラス
    WNDCLASSEXW wc = {};

    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;

    if (!RegisterClassExW(&wc))
    {
        MessageBoxW(
            nullptr,
            L"ウィンドウクラスの登録に失敗しました。",
            L"Desktop Clock",
            MB_ICONERROR
        );

        return 1;
    }

    // 設定ウィンドウクラス
    WNDCLASSEXW swc = {};

    swc.cbSize = sizeof(WNDCLASSEXW);
    swc.lpfnWndProc = SettingsProc;
    swc.hInstance = hInstance;
    swc.lpszClassName = L"DesktopClockSettings";
    swc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    swc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassExW(&swc))
    {
        MessageBoxW(
            nullptr,
            L"設定画面クラスの登録に失敗しました。",
            L"Desktop Clock",
            MB_ICONERROR
        );

        if (g_hFont)
            DeleteObject(g_hFont);

        return 1;
    }

    // 時計ウィンドウ作成
    HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED |
        WS_EX_TOPMOST |
        WS_EX_TOOLWINDOW,

        CLASS_NAME,
        L"Desktop Clock",

        WS_POPUP,

        CW_USEDEFAULT,
        CW_USEDEFAULT,
        WINDOW_WIDTH,
        WINDOW_HEIGHT,

        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hwnd)
    {
        MessageBoxW(
            nullptr,
            L"ウィンドウの作成に失敗しました。",
            L"Desktop Clock",
            MB_ICONERROR
        );

        if (g_hFont)
            DeleteObject(g_hFont);

        return 1;
    }

    // 時計ウィンドウのハンドルを保存
    g_hClockWindow = hwnd;

    // 黒色を透明にする
    SetLayeredWindowAttributes(
        hwnd,
        TRANSPARENT_COLOR,
        0,
        LWA_COLORKEY
    );

    ShowWindow(hwnd, nCmdShow);

    UpdateWindow(hwnd);

    // 初期ウィンドウサイズを自動調整
    AdjustWindowSize(hwnd);

    // メッセージループ
    MSG msg = {};

    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
