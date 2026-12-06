/* Run from the repository root after building mic-watch.dll. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static const wchar_t *titles[] = {
    L"Waiting for audio samples", L"Watching both inputs", L"Microphone is very quiet",
    L"No fresh microphone samples", L"Microphone muted in OBS", L"Microphone source unavailable",
    L"Other source unavailable", L"No fresh audio from other input", L"Other source muted in OBS"
};
static const wchar_t desktop_prefix[] = L"OBSMicWatchPanelTest-";
static void (*show)(int);

static HWND find_panel(void)
{
    return FindWindowW(L"OBSMicWatchStatusPanel", L"OBS Mic Watch");
}

static HWND show_state(int state)
{
    show(state);
    ULONGLONG deadline = GetTickCount64() + 2000;
    do {
        HWND frame = find_panel();
        if (frame && IsWindowVisible(frame)) {
            wchar_t title[128];
            HWND label = FindWindowExW(frame, NULL, L"STATIC", NULL);
            if (GetWindowTextW(label, title, 128) && wcscmp(title, titles[state]) == 0) return frame;
        }
        Sleep(5);
    } while (GetTickCount64() < deadline);
    fwprintf(stderr, L"Timed out waiting for state %d (%ls).\n", state, titles[state]);
    return NULL;
}

static BOOL text_fits(HWND label, UINT flags, UINT dpi)
{
    wchar_t text[256];
    RECT bounds, measured;
    if (!GetWindowTextW(label, text, 256) || !GetClientRect(label, &bounds)) {
        fprintf(stderr, "Missing label or text at %u DPI.\n", dpi);
        return FALSE;
    }
    HDC dc = GetDC(label);
    HFONT font = (HFONT)SendMessageW(label, WM_GETFONT, 0, 0);
    if (!dc || !font) {
        if (dc) ReleaseDC(label, dc);
        fprintf(stderr, "Could not measure the label font at %u DPI.\n", dpi);
        return FALSE;
    }
    HGDIOBJ old = SelectObject(dc, font);
    measured = bounds;
    int height = DrawTextW(dc, text, -1, &measured, DT_NOPREFIX | DT_CALCRECT | flags);
    SelectObject(dc, old);
    ReleaseDC(label, dc);
    if (height && measured.right <= bounds.right && measured.bottom <= bounds.bottom) return TRUE;
    fwprintf(stderr, L"At %u DPI, [%ls] needs %ld x %ld pixels but has %ld x %ld.\n",
        dpi, text, measured.right, measured.bottom, bounds.right, bounds.bottom);
    return FALSE;
}

static BOOL check_panel(void)
{
    HWND frame = show_state(0);
    if (!frame) return FALSE;
    LONG_PTR required = WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    if ((GetWindowLongPtrW(frame, GWL_EXSTYLE) & required) != required) {
        fprintf(stderr, "Panel lost its topmost, non-activating tool-window style.\n");
        return FALSE;
    }
    RECT original;
    GetWindowRect(frame, &original);
    UINT original_dpi = GetDpiForWindow(frame);
    const UINT dpis[] = {96, 120, 144, 192};
    LONG previous_size = 0;
    for (unsigned i = 0; i < ARRAYSIZE(dpis); ++i) {
        UINT dpi = dpis[i];
        RECT next = original;
        next.right = next.left + MulDiv(original.right - original.left, dpi, original_dpi);
        next.bottom = next.top + MulDiv(original.bottom - original.top, dpi, original_dpi);
        SendMessageW(frame, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), (LPARAM)&next);
        HWND title = FindWindowExW(frame, NULL, L"STATIC", NULL);
        HWND detail = FindWindowExW(frame, title, L"STATIC", NULL);
        HFONT font = (HFONT)SendMessageW(title, WM_GETFONT, 0, 0);
        LOGFONTW metrics;
        if (!GetObjectW(font, sizeof(metrics), &metrics) || labs(metrics.lfHeight) <= previous_size) {
            fprintf(stderr, "The headline font did not scale at %u DPI.\n", dpi);
            return FALSE;
        }
        previous_size = labs(metrics.lfHeight);
        for (int state = 0; state < (int)ARRAYSIZE(titles); ++state) {
            if (!show_state(state)) return FALSE;
            if (!text_fits(title, DT_SINGLELINE, dpi) || !text_fits(detail, DT_WORDBREAK, dpi)) return FALSE;
        }
    }
    return TRUE;
}

static int run_checks(void)
{
    wchar_t name[64];
    DWORD needed;
    if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, name, sizeof(name), &needed)
        || wcsncmp(name, desktop_prefix, wcslen(desktop_prefix)) != 0) {
        fprintf(stderr, "The panel test requires its private desktop.\n");
        return 1;
    }
    HMODULE dll = LoadLibraryW(L".\\mic-watch.dll");
    if (!dll) {
        fprintf(stderr, "Could not load .\\mic-watch.dll (error %lu). Build it and run from the repository root.\n", GetLastError());
        return 1;
    }
    show = (void (*)(int))(void *)GetProcAddress(dll, "mw_panel");
    void (*close_panel)(void) = (void (*)(void))(void *)GetProcAddress(dll, "mw_close_panel");
    if (!show || !close_panel) {
        fprintf(stderr, "The DLL lacks the panel exports.\n");
        FreeLibrary(dll);
        return 1;
    }
    BOOL passed = check_panel();
    close_panel();
    FreeLibrary(dll);
    if (passed) puts("Panel passed all nine states at 100%, 125%, 150%, and 200% scaling, and all three window styles.");
    return passed ? 0 : 1;
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) return run_checks();
    /* Launch the whole child process on an unshown desktop, including the DLL's UI thread. */
    wchar_t name[64], exe[MAX_PATH], command[] = L"panel-test child";
    swprintf(name, ARRAYSIZE(name), L"%ls%lu", desktop_prefix, GetCurrentProcessId());
    HDESK desktop = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desktop) {
        fprintf(stderr, "Could not create a private desktop (error %lu).\n", GetLastError());
        return 1;
    }
    STARTUPINFOW startup = { .cb = sizeof(startup), .lpDesktop = name };
    PROCESS_INFORMATION child;
    DWORD result = 1;
    if (GetModuleFileNameW(NULL, exe, ARRAYSIZE(exe)) &&
        CreateProcessW(exe, command, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &child)) {
        if (WaitForSingleObject(child.hProcess, 30000) == WAIT_OBJECT_0) {
            GetExitCodeProcess(child.hProcess, &result);
        } else {
            fprintf(stderr, "The isolated panel test did not finish within 30 seconds.\n");
            TerminateProcess(child.hProcess, 1);
        }
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    } else {
        fprintf(stderr, "Could not start the private-desktop test (error %lu).\n", GetLastError());
    }
    CloseDesktop(desktop);
    return (int)result;
}
