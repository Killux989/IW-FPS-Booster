// FPS Booster for Call of Duty: Infinite Warfare
// SPDX-License-Identifier: AGPL-3.0-only
// Based on iw-fps-unlocker by TacoCake (https://gitlab.com/TacoCake/iw-fps-unlocker), modified December 2026.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#define CHECK_MS 500
#define HOTKEY_ID 1
#define QUIT_ID 2
#define TRAY_MESSAGE (WM_APP + 1)
#define LOG_MAX_BYTES (1024 * 1024)

const wchar_t GAME_TITLE[] = L"Call of Duty\u00AE Infinite Warfare";
const wchar_t APP_NAME[] = L"FPS-Booster";
const DWORD_PTR FPS_POINTER = 0x146005758; // the game's com_maxfps setting, empty until a mode is loaded

const unsigned MIN_CAP = 30;
const unsigned MAX_CAP = 300;
const unsigned UNLIMITED = 1000; // highest value the game accepts, the last slider position

// The game keeps two copies of the limit, each with a checksum.
struct FpsLimit {
    unsigned value;
    unsigned checksum;
    unsigned char unused[8];
};

constexpr unsigned checksumOf(unsigned value) { return value ^ 0xC3E352D0; }
static_assert(checksumOf(85) == 0xC3E35285 && checksumOf(1000) == 0xC3E35138, "checksums seen in the game");
static_assert(sizeof(FpsLimit) == 16, "must match the game's layout");

HWND panel, capLabel, statusLabel, slider;
HBRUSH background;
HANDLE gameProcess;
DWORD gamePid;
bool hotkeyOn;
unsigned cap;

std::wstring fileNextToExe(const wchar_t* extension)
{
    wchar_t exe[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (length == 0 || length == MAX_PATH) return L"";
    std::wstring path(exe);
    return path.substr(0, path.find_last_of(L"\\/") + 1) + APP_NAME + extension;
}

// Appends to FPS-Booster.log, skipping a message identical to the previous one.
void writeLog(const char* format, ...)
{
    static char last[512];
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (strcmp(message, last) == 0) return;
    strcpy(last, message);

    std::wstring path = fileNextToExe(L".log");
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) && info.nFileSizeLow > LOG_MAX_BYTES)
        MoveFileExW(path.c_str(), (path + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);

    FILE* file = _wfopen(path.c_str(), L"a");
    if (!file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(file, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, message);
    fclose(file); // closed every time, so the last line survives a crash
}

LONG WINAPI logOwnCrash(EXCEPTION_POINTERS* e)
{
    writeLog("FPS BOOSTER CRASHED: exception 0x%08lX at %p", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Sets the cap in the game. Returns true if it is in place.
bool applyCap()
{
    if (!gameProcess) return false;

    DWORD_PTR setting = 0;
    if (!ReadProcessMemory(gameProcess, reinterpret_cast<LPCVOID>(FPS_POINTER), &setting, sizeof(setting), NULL)) {
        writeLog("Nothing written: cannot read pointer at 0x%llX (error %lu)", (unsigned long long)FPS_POINTER, GetLastError());
        return false;
    }
    if (setting == 0) {
        writeLog("FPS setting not loaded yet (normal at the main menu)");
        return false;
    }

    DWORD_PTR address = setting + 0x10;
    FpsLimit now[2];
    if (!ReadProcessMemory(gameProcess, reinterpret_cast<LPCVOID>(address), now, sizeof(now), NULL)) {
        writeLog("Nothing written: cannot read FPS limit at 0x%llX (error %lu)", (unsigned long long)address, GetLastError());
        return false;
    }

    // Anything else here means the address is wrong for this game version, and writing could crash the game.
    if (now[0].value < 1 || now[0].value > UNLIMITED || now[0].checksum != checksumOf(now[0].value) || now[1].value < 1 || now[1].value > UNLIMITED) {
        writeLog("Nothing written: unexpected data at 0x%llX, probably a different game version: %08X %08X, %08X %08X",
            (unsigned long long)address, now[0].value, now[0].checksum, now[1].value, now[1].checksum);
        return false;
    }

    const unsigned wanted[2] = { cap, checksumOf(cap) };
    bool changed = false;
    for (int i = 0; i < 2; i++) {
        if (now[i].value == wanted[0] && now[i].checksum == wanted[1]) continue;
        if (!WriteProcessMemory(gameProcess, reinterpret_cast<LPVOID>(address + i * sizeof(FpsLimit)), wanted, sizeof(wanted), NULL)) {
            writeLog("Cannot write FPS limit at 0x%llX (error %lu)", (unsigned long long)address, GetLastError());
            return false;
        }
        changed = true;
    }
    // Slider drags are logged once, when the panel closes
    if (changed && !IsWindowVisible(panel)) writeLog("Limit was %u, set to %u at 0x%llX", now[0].value, cap, (unsigned long long)address);
    return true;
}

void updatePanel()
{
    wchar_t text[64];
    if (cap == UNLIMITED) wcscpy(text, L"FPS cap: Unlimited");
    else swprintf(text, 64, L"FPS cap: %u", cap);
    SetWindowTextW(capLabel, text);
    SetWindowTextW(statusLabel, applyCap() ? L"Active in game.  Esc to close" : L"Applies once a mode is loaded.  Esc to close");
}

void hidePanel()
{
    if (!IsWindowVisible(panel)) return;
    ShowWindow(panel, SW_HIDE);
    if (!WritePrivateProfileStringW(L"settings", L"fps", std::to_wstring(cap).c_str(), fileNextToExe(L".ini").c_str()))
        writeLog("Cannot save the cap (error %lu)", GetLastError());
    writeLog("Cap chosen: %u", cap);
}

void closePanel()
{
    SetForegroundWindow(FindWindowW(0, GAME_TITLE));
    hidePanel();
}

void showPanel()
{
    RECT game = {}, own = {};
    GetWindowRect(FindWindowW(0, GAME_TITLE), &game);
    GetWindowRect(panel, &own);
    int x = (game.left + game.right - (own.right - own.left)) / 2;
    int y = (game.top + game.bottom - (own.bottom - own.top)) / 2;
    updatePanel();
    SetWindowPos(panel, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    SetFocus(slider);
    ClipCursor(NULL); // the game may have locked the mouse to its window
}

// Finds the game, notices when it exits, and keeps the cap in place since it resets when switching gamemodes.
void checkGame()
{
    if (gameProcess && WaitForSingleObject(gameProcess, 0) != WAIT_TIMEOUT) {
        DWORD exitCode = 0;
        GetExitCodeProcess(gameProcess, &exitCode);
        // Windows exception codes such as 0xC0000005 (access violation) start with 0xC
        writeLog("Game %s (pid %lu, exit code 0x%08lX)", exitCode >= 0xC0000000 ? "CRASHED" : "closed", gamePid, exitCode);
        CloseHandle(gameProcess);
        gameProcess = NULL;
        gamePid = 0;
        hidePanel();
    }

    if (!gameProcess) {
        HWND window = FindWindowW(0, GAME_TITLE);
        if (window) {
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            gameProcess = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, false, pid);
            if (gameProcess) {
                gamePid = pid;
                writeLog("Found game (pid %lu)", pid);
            }
            else writeLog("Cannot open game process %lu (error %lu; 5 = access denied)", pid, GetLastError());
        }
        else writeLog("Waiting for the game window");
    }

    if (IsWindowVisible(panel)) updatePanel();
    else applyCap();

    // Only claim Ctrl+Tab while the game or the panel is in front, so it keeps working in other programs.
    DWORD frontPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &frontPid);
    bool wantHotkey = gameProcess && (frontPid == gamePid || frontPid == GetCurrentProcessId());
    if (wantHotkey && !hotkeyOn) {
        hotkeyOn = RegisterHotKey(panel, HOTKEY_ID, MOD_CONTROL | MOD_NOREPEAT, VK_TAB);
        if (!hotkeyOn) writeLog("Cannot use Ctrl+Tab (error %lu; 1409 = taken by another program)", GetLastError());
    }
    else if (!wantHotkey && hotkeyOn) {
        UnregisterHotKey(panel, HOTKEY_ID);
        hotkeyOn = false;
    }
}

void setTrayIcon(DWORD action)
{
    NOTIFYICONDATAW icon = {};
    icon.cbSize = sizeof(icon);
    icon.hWnd = panel;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = TRAY_MESSAGE;
    icon.hIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wcscpy(icon.szTip, L"FPS Booster");
    if (!Shell_NotifyIconW(action, &icon)) writeLog("Cannot update the tray icon");
}

void showTrayMenu()
{
    POINT mouse;
    GetCursorPos(&mouse);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, QUIT_ID, L"Quit");
    SetForegroundWindow(panel); // without this the menu stays open when clicking elsewhere
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, mouse.x, mouse.y, 0, panel, NULL);
    DestroyMenu(menu);
}

LRESULT CALLBACK panelProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (message == taskbarCreated) setTrayIcon(NIM_ADD); // Explorer restarted and lost the icon

    switch (message) {
    case TRAY_MESSAGE:
        if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) showTrayMenu();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == QUIT_ID) DestroyWindow(panel);
        return 0;
    case WM_DESTROY:
        setTrayIcon(NIM_DELETE);
        writeLog("FPS Booster quit");
        PostQuitMessage(0);
        return 0;
    case WM_TIMER:
        checkGame();
        return 0;
    case WM_HOTKEY:
        if (IsWindowVisible(panel)) closePanel();
        else showPanel();
        return 0;
    case WM_HSCROLL: {
        unsigned position = (unsigned)SendMessageW(slider, TBM_GETPOS, 0, 0);
        cap = position > MAX_CAP ? UNLIMITED : position;
        updatePanel();
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) hidePanel();
        return 0;
    case WM_CLOSE:
        closePanel();
        return 0;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wParam, RGB(240, 240, 240));
        SetBkColor((HDC)wParam, RGB(24, 24, 28));
        return (LRESULT)background;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool createPanel(HINSTANCE instance)
{
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_BAR_CLASSES };
    InitCommonControlsEx(&controls);
    background = CreateSolidBrush(RGB(24, 24, 28));

    WNDCLASSW type = {};
    type.lpfnWndProc = panelProc;
    type.hInstance = instance;
    type.hCursor = LoadCursor(NULL, IDC_ARROW);
    type.hbrBackground = background;
    type.lpszClassName = APP_NAME;
    if (!RegisterClassW(&type)) return false;

    panel = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, APP_NAME, L"FPS cap", WS_POPUP | WS_BORDER, 0, 0, 420, 130, NULL, NULL, instance, NULL);
    capLabel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER, 10, 12, 398, 28, panel, NULL, instance, NULL);
    slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"FPS cap", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, 10, 48, 398, 32, panel, NULL, instance, NULL);
    statusLabel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER, 10, 92, 398, 22, panel, NULL, instance, NULL);
    if (!panel || !capLabel || !slider || !statusLabel) return false;

    SendMessageW(capLabel, WM_SETFONT, (WPARAM)CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), FALSE);
    SendMessageW(statusLabel, WM_SETFONT, (WPARAM)CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), FALSE);
    SendMessageW(slider, TBM_SETRANGE, FALSE, MAKELPARAM(MIN_CAP, MAX_CAP + 1));
    SendMessageW(slider, TBM_SETPAGESIZE, 0, 10);
    SendMessageW(slider, TBM_SETPOS, TRUE, cap == UNLIMITED ? MAX_CAP + 1 : cap);
    setTrayIcon(NIM_ADD);
    return SetTimer(panel, 1, CHECK_MS, NULL) != 0;
}

int CALLBACK WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int)
{
    // Two copies with different caps would keep overwriting each other
    CreateMutexW(NULL, FALSE, APP_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    SetUnhandledExceptionFilter(logOwnCrash);
    cap = GetPrivateProfileIntW(L"settings", L"fps", UNLIMITED, fileNextToExe(L".ini").c_str());
    if (cap > MAX_CAP) cap = UNLIMITED;
    else if (cap < MIN_CAP) cap = MIN_CAP;
    writeLog("FPS Booster started (pid %lu, cap %u)", GetCurrentProcessId(), cap);

    if (!createPanel(instance)) {
        writeLog("Cannot create the panel (error %lu)", GetLastError());
        return 1;
    }

    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
            closePanel();
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
