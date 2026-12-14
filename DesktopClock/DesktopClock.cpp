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

#include <windows.h>
#include <windowsx.h>
#include <string>

#pragma comment(lib, "User32.lib")
#pragma comment(lib, "Gdi32.lib")

// ========================================
// Desktop Clock
// ========================================

// 時計の表示設定
constexpr COLORREF TRANSPARENT_COLOR = RGB(0, 0, 0);

// 文字色
constexpr COLORREF TEXT_COLOR = RGB(0, 255, 255);

// 文字の縁取り色
constexpr COLORREF OUTLINE_COLOR = RGB(0, 0, 255);

// 縁取りの太さ
constexpr int OUTLINE_SIZE = 2;


constexpr int WINDOW_WIDTH = 650;
constexpr int WINDOW_HEIGHT = 180;
constexpr int FONT_SIZE = 100;

constexpr UINT TIMER_ID = 1;

HFONT g_hFont = nullptr;

// ========================================
// 時計の描画
// ========================================

void DrawClock(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);

    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;

    // メモリDC作成
    HDC memDC = CreateCompatibleDC(hdc);

    HBITMAP memBitmap =
        CreateCompatibleBitmap(hdc, width, height);

    HBITMAP oldBitmap =
        (HBITMAP)SelectObject(memDC, memBitmap);

    // 背景を透明色で塗る
    HBRUSH hBrush =
        CreateSolidBrush(TRANSPARENT_COLOR);

    FillRect(memDC, &rc, hBrush);
    DeleteObject(hBrush);

    // 時刻取得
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

    int x = (width - textSize.cx) / 2;
    int y = (height - textSize.cy) / 2;

    // 縁取り描画
    SetTextColor(memDC, OUTLINE_COLOR);

    for (int dx = -OUTLINE_SIZE; dx <= OUTLINE_SIZE; dx++)
    {
        for (int dy = -OUTLINE_SIZE; dy <= OUTLINE_SIZE; dy++)
        {
            if (dx == 0 && dy == 0)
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
    SetTextColor(memDC, TEXT_COLOR);

    TextOutW(
        memDC,
        x,
        y,
        timeText,
        (int)wcslen(timeText)
    );

    SelectObject(memDC, oldFont);

    // 完成した画像を画面に転送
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

    // リソース解放
    SelectObject(memDC, oldBitmap);

    DeleteObject(memBitmap);
    DeleteDC(memDC);

    EndPaint(hwnd, &ps);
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
        // フォント作成
        g_hFont = CreateFontW(
            FONT_SIZE,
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
            L"Segoe UI"
        );

        // 1秒ごとに更新
        SetTimer(hwnd, TIMER_ID, 1000, nullptr);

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
        // 背景消去によるちらつきを抑制
        return 1;
    }

    case WM_LBUTTONDOWN:
    {
        // マウスドラッグでウィンドウ移動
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
        // ESCキーで終了
        if (wParam == VK_ESCAPE)
        {
            DestroyWindow(hwnd);
        }

        return 0;
    }

    case WM_DESTROY:
    {
        KillTimer(hwnd, TIMER_ID);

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
    // DPI設定
    SetProcessDPIAware();

    const wchar_t CLASS_NAME[] = L"DesktopClockClass";

    // ウィンドウクラス登録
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

    // ウィンドウ作成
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

        return 1;
    }

    // 黒色を透明色に指定
    SetLayeredWindowAttributes(
        hwnd,
        TRANSPARENT_COLOR,
        0,
        LWA_COLORKEY
    );

    // 表示
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // メッセージループ
    MSG msg = {};

    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
