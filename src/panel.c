/* Operator-only Windows status panel. Its window and messages belong to a dedicated thread. */
#define WIN32_LEAN_AND_MEAN
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0A00
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

enum symbol { CLOCK, CHECK, QUIET, ERROR_MARK, PAUSE };
struct status {
    enum symbol symbol;
    const wchar_t *title;
    const wchar_t *detail;
};
/* Indices are the detector.lua states passed to mw_panel. */
static const struct status statuses[] = {
    { CLOCK, L"Waiting for audio samples", L"Listening for the first samples from both inputs." },
    { CHECK, L"Watching both inputs", L"Both sources are delivering audio samples." },
    { QUIET, L"Microphone is very quiet", L"The other input is active. Check the mic if you're speaking." },
    { ERROR_MARK, L"No fresh microphone samples", L"Check the microphone device and its OBS source." },
    { PAUSE, L"Microphone muted in OBS", L"The microphone's mute is on in the OBS mixer." },
    { ERROR_MARK, L"Microphone source unavailable", L"Check the microphone selected in the script settings." },
    { ERROR_MARK, L"Other source unavailable", L"Check the second input selected in the script settings." },
    { ERROR_MARK, L"No fresh audio from other input", L"Check whether the other source is still supplying audio." },
    { PAUSE, L"Other source muted in OBS", L"The second input's mute is on in the OBS mixer." }
};

#define PANEL_UPDATE (WM_APP + 1)
enum { HIDDEN = -1, STOP = -2, PANEL_WIDTH = 390, PANEL_HEIGHT = 91 };
static const wchar_t class_name[] = L"OBSMicWatchStatusPanel";
static SRWLOCK lifecycle = SRWLOCK_INIT;
static volatile LONG requested = HIDDEN;
static PVOID volatile live_window;
static HANDLE worker;

struct panel {
    HWND title, detail;
    HFONT title_font, detail_font;
    UINT dpi;
    LONG current;
    BOOL high_contrast;
};

static int px(const struct panel *p, int dip) { return MulDiv(dip, p->dpi, 96); }

static void set_contrast(struct panel *p)
{
    HIGHCONTRASTW contrast = { .cbSize = sizeof(contrast) };
    p->high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0)
        && (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

static COLORREF background(const struct panel *p)
{
    return p->high_contrast ? GetSysColor(COLOR_WINDOW) : RGB(247, 249, 252);
}

static void set_font(const struct panel *p, HWND label, HFONT *previous, int size, int weight)
{
    HFONT next = CreateFontW(-px(p, size), 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH, L"Segoe UI");
    if (next) {
        SendMessageW(label, WM_SETFONT, (WPARAM)next, FALSE);
        if (*previous) DeleteObject(*previous);
        *previous = next;
    }
}

static void layout(HWND frame, const struct panel *p)
{
    RECT area;
    GetClientRect(frame, &area);
    int left = px(p, 72), width = max(1, area.right - left - px(p, 16));
    MoveWindow(p->title, left, px(p, 13), width, px(p, 27), TRUE);
    MoveWindow(p->detail, left, px(p, 43), width, max(1, area.bottom - px(p, 50)), TRUE);
}

static void paint_panel(HWND frame, HDC dc, const struct panel *p)
{
    RECT area;
    GetClientRect(frame, &area);
    HBRUSH brush = (HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc, background(p));
    FillRect(dc, &area, brush);
    if (p->current < 0) return;

    enum symbol symbol = statuses[p->current].symbol;
    COLORREF ink, tint;
    switch (symbol) {
    case CLOCK: ink = RGB(43, 85, 141); tint = RGB(223, 235, 251); break;
    case CHECK: ink = RGB(11, 109, 86); tint = RGB(216, 241, 231); break;
    case ERROR_MARK: ink = RGB(167, 45, 57); tint = RGB(251, 224, 225); break;
    default: ink = RGB(138, 79, 10); tint = RGB(251, 236, 203); break;
    }
    if (p->high_contrast) { ink = GetSysColor(COLOR_HIGHLIGHTTEXT); tint = GetSysColor(COLOR_HIGHLIGHT); }
    int saved = SaveDC(dc);
    SetDCBrushColor(dc, tint);
    SelectObject(dc, brush);
    SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, px(p, 16), px(p, 18), px(p, 58), px(p, 60));

    HPEN pen = CreatePen(PS_SOLID, px(p, 3), ink);
    SelectObject(dc, pen);
    SetDCBrushColor(dc, ink);
    switch (symbol) {
    case CHECK:
        MoveToEx(dc, px(p, 28), px(p, 39), NULL);
        LineTo(dc, px(p, 34), px(p, 45)); LineTo(dc, px(p, 46), px(p, 32));
        break;
    case CLOCK:
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, px(p, 27), px(p, 29), px(p, 47), px(p, 49));
        MoveToEx(dc, px(p, 37), px(p, 32), NULL);
        LineTo(dc, px(p, 37), px(p, 39)); LineTo(dc, px(p, 42), px(p, 42));
        break;
    case PAUSE:
        SelectObject(dc, GetStockObject(NULL_PEN));
        Rectangle(dc, px(p, 30), px(p, 30), px(p, 35), px(p, 48));
        Rectangle(dc, px(p, 39), px(p, 30), px(p, 44), px(p, 48));
        break;
    default:
        MoveToEx(dc, px(p, 37), px(p, 29), NULL); LineTo(dc, px(p, 37), px(p, 41));
        SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, px(p, 35), px(p, 44), px(p, 40), px(p, 49));
        break;
    }
    RestoreDC(dc, saved);
    DeleteObject(pen);
}

static LRESULT CALLBACK panel_proc(HWND frame, UINT msg, WPARAM w, LPARAM l)
{
    struct panel *p = (struct panel *)GetWindowLongPtrW(frame, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        p = ((CREATESTRUCTW *)l)->lpCreateParams;
        SetWindowLongPtrW(frame, GWLP_USERDATA, (LONG_PTR)p);
    }
    if (!p) return DefWindowProcW(frame, msg, w, l);
    switch (msg) {
    case WM_CREATE: {
        const DWORD style = WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX;
        p->title = CreateWindowW(L"STATIC", L"", style, 0, 0, 0, 0, frame, NULL, NULL, NULL);
        p->detail = CreateWindowW(L"STATIC", L"", style, 0, 0, 0, 0, frame, NULL, NULL, NULL);
        if (!p->title || !p->detail) return -1;
        p->dpi = GetDpiForWindow(frame);
        set_font(p, p->title, &p->title_font, 19, FW_SEMIBOLD);
        set_font(p, p->detail, &p->detail_font, 15, FW_NORMAL);
        set_contrast(p);
        return 0;
    }
    case WM_DPICHANGED: {
        RECT *suggested = (RECT *)l;
        p->dpi = HIWORD(w);
        set_font(p, p->title, &p->title_font, 19, FW_SEMIBOLD);
        set_font(p, p->detail, &p->detail_font, 15, FW_NORMAL);
        SetWindowPos(frame, NULL, suggested->left, suggested->top, suggested->right - suggested->left,
            suggested->bottom - suggested->top, SWP_NOACTIVATE | SWP_NOZORDER);
        return 0;
    }
    case WM_SIZE: layout(frame, p); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        set_contrast(p);
        RedrawWindow(frame, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
        break;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w;
        COLORREF fg = p->high_contrast ? GetSysColor(COLOR_WINDOWTEXT) :
            ((HWND)l == p->title ? RGB(23, 38, 55) : RGB(62, 81, 102));
        SetTextColor(dc, fg);
        SetBkColor(dc, background(p));
        SetDCBrushColor(dc, background(p));
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(frame, &paint);
        paint_panel(frame, dc, p);
        EndPaint(frame, &paint);
        return 0;
    }
    case WM_PRINTCLIENT: paint_panel(frame, (HDC)w, p); return 0;
    case PANEL_UPDATE: {
        LONG current = InterlockedCompareExchange(&requested, 0, 0);
        if (current == STOP) { DestroyWindow(frame); return 0; }
        if (current == p->current) return 0;
        p->current = current;
        if (current == HIDDEN) { ShowWindow(frame, SW_HIDE); return 0; }
        SetWindowTextW(p->title, statuses[current].title);
        SetWindowTextW(p->detail, statuses[current].detail);
        InvalidateRect(frame, NULL, FALSE);
        ShowWindow(frame, SW_SHOWNOACTIVATE);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(frame, msg, w, l);
}

static DWORD WINAPI panel_loop(void *unused)
{
    (void)unused;
    HMODULE module;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        class_name, &module)) return 1;
    WNDCLASSW cls = { .lpfnWndProc = panel_proc, .hInstance = module, .lpszClassName = class_name,
        .hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512)) };
    if (!RegisterClassW(&cls)) return 1;

    struct panel p = { .current = HIDDEN, .dpi = 96 };
    MONITORINFO monitor = { .cbSize = sizeof(monitor) };
    GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY), &monitor);
    RECT work = monitor.rcWork;
    DWORD style = WS_POPUP | WS_CAPTION | WS_CLIPCHILDREN;
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE;
    HWND frame = CreateWindowExW(ex, class_name, L"OBS Mic Watch", style, work.left, work.top,
        1, 1, NULL, NULL, module, &p);
    if (frame) {
        RECT size = { 0, 0, px(&p, PANEL_WIDTH), px(&p, PANEL_HEIGHT) };
        AdjustWindowRectExForDpi(&size, style, FALSE, ex, p.dpi);
        int width = min(size.right - size.left, work.right - work.left);
        int height = min(size.bottom - size.top, work.bottom - work.top);
        SetWindowPos(frame, NULL, max(work.left, work.right - width - px(&p, 16)),
            min(work.bottom - height, work.top + px(&p, 16)), width, height, SWP_NOACTIVATE | SWP_NOZORDER);
        /* Publish before reading requested to catch changes made during startup. */
        InterlockedExchangePointer(&live_window, frame);
        SendMessageW(frame, PANEL_UPDATE, 0, 0);
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        InterlockedExchangePointer(&live_window, NULL);
        if (IsWindow(frame)) DestroyWindow(frame);
    }
    if (p.title_font) DeleteObject(p.title_font);
    if (p.detail_font) DeleteObject(p.detail_font);
    UnregisterClassW(class_name, module);
    return frame ? 0 : 1;
}

static void request_state(LONG current)
{
    InterlockedExchange(&requested, current);
    HWND frame = (HWND)InterlockedCompareExchangePointer(&live_window, NULL, NULL);
    if (frame) PostMessageW(frame, PANEL_UPDATE, 0, 0);
}

__declspec(dllexport) void mw_panel(int current)
{
    if (current < 0 || current >= (int)(sizeof(statuses) / sizeof(statuses[0]))) current = HIDDEN;
    AcquireSRWLockExclusive(&lifecycle);
    if (worker && WaitForSingleObject(worker, 0) == WAIT_OBJECT_0) {
        CloseHandle(worker);
        worker = NULL;
    }
    request_state(current);
    if (current >= 0 && !worker) worker = CreateThread(NULL, 0, panel_loop, NULL, 0, NULL);
    ReleaseSRWLockExclusive(&lifecycle);
}

__declspec(dllexport) void mw_close_panel(void)
{
    AcquireSRWLockExclusive(&lifecycle);
    if (worker) {
        request_state(STOP);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        worker = NULL;
    }
    ReleaseSRWLockExclusive(&lifecycle);
}
