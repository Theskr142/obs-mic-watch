/* Operator-only Windows status panel. Its message loop never blocks OBS. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static const wchar_t *messages[] = {
    L"Waiting for audio samples...",
    L"Watching both inputs",
    L"Mic very quiet while the other side is active",
    L"No fresh microphone samples",
    L"Microphone muted in OBS",
    L"Microphone source unavailable",
    L"Other source unavailable",
    L"No fresh samples from the other source",
    L"Other source muted in OBS"
};
static volatile LONG state = -1;
static HANDLE worker, stop_event;

static DWORD WINAPI panel_loop(void *unused)
{
    (void)unused;
    HWND frame = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        L"STATIC", L"OBS Mic Watch", WS_POPUP | WS_CAPTION | WS_BORDER,
        CW_USEDEFAULT, CW_USEDEFAULT, 420, 86, NULL, NULL, NULL, NULL);
    if (!frame) return 1;
    HWND label = CreateWindowW(L"STATIC", L"", WS_VISIBLE | WS_CHILD | SS_CENTER | SS_CENTERIMAGE,
        0, 0, 414, 52, frame, NULL, NULL, NULL);
    SendMessageW(label, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    LONG previous = -2;
    while (MsgWaitForMultipleObjects(1, &stop_event, FALSE, 100, QS_ALLINPUT) != WAIT_OBJECT_0) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        LONG current = InterlockedCompareExchange(&state, 0, 0);
        if (current != previous) {
            if (current >= 0 && current < (LONG)(sizeof(messages) / sizeof(messages[0]))) {
                SetWindowTextW(label, messages[current]);
                ShowWindow(frame, SW_SHOWNOACTIVATE);
            } else {
                ShowWindow(frame, SW_HIDE);
            }
            previous = current;
        }
    }
    DestroyWindow(frame);
    return 0;
}

__declspec(dllexport) void mw_panel(int current)
{
    InterlockedExchange(&state, current);
    if (current >= 0 && !worker) {
        stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (!stop_event) return;
        worker = CreateThread(NULL, 0, panel_loop, NULL, 0, NULL);
        if (!worker) { CloseHandle(stop_event); stop_event = NULL; }
    }
}

__declspec(dllexport) void mw_close_panel(void)
{
    if (!worker) return;
    SetEvent(stop_event);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    CloseHandle(stop_event);
    worker = stop_event = NULL;
}
