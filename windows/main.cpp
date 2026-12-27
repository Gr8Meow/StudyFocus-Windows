#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <ctime>
#include <cwctype>
#include <fstream>
#include <string>

static const wchar_t* SUBJECTS[] = {L"Biology", L"Chemistry", L"Physics"};
static const int LENGTHS[] = {25, 45, 60, 90, 120};
// Apps you can use during a session. Add your own here (lowercase).
static const wchar_t* ALLOWED[] = {
    L"studyfocus.exe", L"explorer.exe", L"zoom.exe", L"notepad.exe", L"onenote.exe",
    L"acrobat.exe", L"acrord32.exe", L"searchhost.exe", L"startmenuexperiencehost.exe",
    L"shellexperiencehost.exe", L"lockapp.exe"};
static const wchar_t* BROWSERS[] = {L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe"};
enum { ID_START = 1, ID_CLASS, ID_STOP };

static HWND win, clockText, statsText, subjectBox, lengthBox, linkBox;
static time_t startAt = 0, endAt = 0;
static int current = 0;
static bool classMode = false;

static std::wstring LogPath() {
    wchar_t dir[MAX_PATH] = L".";
    GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    std::wstring folder = std::wstring(dir) + L"\\StudyFocus";
    CreateDirectoryW(folder.c_str(), nullptr);
    return folder + L"\\log.csv";
}

static int Day(time_t t) {
    tm d{};
    localtime_s(&d, &t);
    return (d.tm_year + 1900) * 10000 + (d.tm_mon + 1) * 100 + d.tm_mday;
}

static std::wstring Hours(int m) {
    return std::to_wstring(m / 60) + L"h " + std::to_wstring(m % 60) + L"m";
}

static void ShowStats() {
    time_t now = time(nullptr);
    int today = 0, week[3] = {0, 0, 0};
    std::wifstream in(LogPath().c_str());
    int day, subject, minutes;
    wchar_t comma;
    while (in >> day >> comma >> subject >> comma >> minutes) {
        if (subject < 0 || subject > 2) continue;
        if (day == Day(now)) today += minutes;
        if (day >= Day(now - 6 * 86400)) week[subject] += minutes;
    }
    tm d{};
    localtime_s(&d, &now);
    int target = d.tm_wday == 6 ? 7 : d.tm_wday == 0 ? 5 : 4;
    std::wstring s = L"Today: " + Hours(today) + L" of " + std::to_wstring(target) + L"h\n\nLast 7 days";
    for (int i = 0; i < 3; i++) s += std::wstring(L"\n") + SUBJECTS[i] + L": " + Hours(week[i]);
    SetWindowTextW(statsText, s.c_str());
}

static void Finish() {
    if (!endAt) return;
    int minutes = (int)((std::min(time(nullptr), endAt) - startAt) / 60);
    std::wofstream out(LogPath().c_str(), std::ios::app);
    out << Day(startAt) << L',' << current << L',' << minutes << L'\n';
    out.close();
    startAt = endAt = 0;
    classMode = false;
    SetWindowTextW(clockText, L"00:00");
    ShowStats();
}

static void Begin(bool isClass) {
    if (endAt) return;
    if (isClass) {
        wchar_t url[500];
        GetWindowTextW(linkBox, url, 500);
        std::wstring u = url;
        if (u.rfind(L"https://www.youtube.com/", 0) != 0 && u.rfind(L"https://youtube.com/", 0) != 0 &&
            u.rfind(L"https://youtu.be/", 0) != 0) {
            MessageBoxW(win, L"Paste a full https YouTube link.", L"Study Focus", MB_OK);
            return;
        }
        ShellExecuteW(win, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    classMode = isClass;
    current = (int)SendMessageW(subjectBox, CB_GETCURSEL, 0, 0);
    startAt = time(nullptr);
    endAt = startAt + LENGTHS[SendMessageW(lengthBox, CB_GETCURSEL, 0, 0)] * 60;
}

static bool InZoomMeeting() {
    return FindWindowW(L"ZPContentViewWndClass", nullptr) ||
           FindWindowW(L"ConfMultiTabContentWndClass", nullptr) ||
           FindWindowW(nullptr, L"Zoom Meeting");
}

// Minimizes the front window if it is not allowed. Nothing is closed, so no work is lost.
static void Guard() {
    HWND front = GetForegroundWindow();
    if (!front) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(front, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return;
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    BOOL ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    if (!ok) return;
    std::wstring name = path;
    name = name.substr(name.find_last_of(L'\\') + 1);
    for (auto& c : name) c = towlower(c);
    for (auto a : ALLOWED)
        if (name == a) return;
    if (classMode) {
        wchar_t title[500] = L"";
        GetWindowTextW(front, title, 500);
        for (auto b : BROWSERS)
            if (name == b && wcsstr(title, L"YouTube")) return;
    }
    ShowWindow(front, SW_MINIMIZE);
}

static HWND Add(const wchar_t* type, const wchar_t* text, DWORD style, int y, int h, int id = 0) {
    HWND c = CreateWindowW(type, text, WS_CHILD | WS_VISIBLE | style, 20, y, 340, h,
                           win, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        win = h;
        clockText = Add(L"STATIC", L"00:00", SS_CENTER, 15, 60);
        SendMessageW(clockText, WM_SETFONT, (WPARAM)CreateFontW(56, 0, 0, 0, FW_BOLD, 0, 0, 0,
            0, 0, 0, 0, 0, L"Segoe UI"), TRUE);
        subjectBox = Add(L"COMBOBOX", L"", CBS_DROPDOWNLIST, 85, 200);
        for (auto s : SUBJECTS) SendMessageW(subjectBox, CB_ADDSTRING, 0, (LPARAM)s);
        lengthBox = Add(L"COMBOBOX", L"", CBS_DROPDOWNLIST, 120, 200);
        for (int m : LENGTHS)
            SendMessageW(lengthBox, CB_ADDSTRING, 0, (LPARAM)(std::to_wstring(m) + L" minutes").c_str());
        SendMessageW(subjectBox, CB_SETCURSEL, 0, 0);
        SendMessageW(lengthBox, CB_SETCURSEL, 0, 0);
        Add(L"STATIC", L"YouTube class link:", 0, 155, 18);
        linkBox = Add(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 175, 24);
        Add(L"BUTTON", L"Start studying", 0, 210, 32, ID_START);
        Add(L"BUTTON", L"Join YouTube class", 0, 248, 32, ID_CLASS);
        Add(L"BUTTON", L"Stop session", 0, 286, 32, ID_STOP);
        statsText = Add(L"STATIC", L"", 0, 335, 110);
        ShowStats();
        SetTimer(h, 1, 1000, nullptr);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_START) Begin(false);
        if (LOWORD(wp) == ID_CLASS) Begin(true);
        if (LOWORD(wp) == ID_STOP) Finish();
        return 0;
    case WM_TIMER: {
        if (endAt && time(nullptr) >= endAt) {
            Finish();
            MessageBeep(MB_ICONASTERISK);
            FlashWindow(h, TRUE);
        }
        if (endAt) {
            int left = (int)(endAt - time(nullptr));
            wchar_t t[16];
            swprintf_s(t, L"%02d:%02d", left / 60, left % 60);
            SetWindowTextW(clockText, t);
        }
        if (endAt || InZoomMeeting()) Guard();
        return 0;
    }
    case WM_CLOSE:
        if (endAt) {
            MessageBoxW(h, L"Stop the session before closing.", L"Study Focus", MB_OK);
            return 0;
        }
        break;
    case WM_ENDSESSION:
        if (wp) Finish();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"StudyFocus";
    RegisterClassW(&wc);
    HWND h = CreateWindowW(L"StudyFocus", L"Study Focus", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, 395, 495, nullptr, nullptr, inst, nullptr);
    ShowWindow(h, show);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(h, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return 0;
}
