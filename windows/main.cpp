#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <ctime>
#include <cwctype>
#include <fstream>
#include <string>

using namespace Gdiplus;
static const wchar_t* SUBJECTS[] = {L"Biology", L"Chemistry", L"Physics"};
static const int LENGTHS[] = {25, 45, 60, 90, 120};
// Apps you can use during a session. Add your own here (lowercase).
static const wchar_t* ALLOWED[] = {
    L"studyfocus.exe", L"explorer.exe", L"zoom.exe", L"notepad.exe", L"onenote.exe",
    L"acrobat.exe", L"acrord32.exe", L"searchhost.exe", L"startmenuexperiencehost.exe",
    L"shellexperiencehost.exe", L"lockapp.exe"};
static const wchar_t* BROWSERS[] = {L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe"};
static const Color SUBJECT_COLOR[] = {Color(255, 236, 72, 153), Color(255, 139, 92, 246), Color(255, 59, 130, 246)};
static const Color BG(255, 11, 16, 38), SIDE(255, 17, 23, 51), CARD(255, 25, 32, 68), INK(255, 240, 242, 255), MUTED(255, 148, 156, 196);

static HWND win, linkBox;
static HBRUSH editBrush;
static time_t startAt = 0, endAt = 0;
static int current = 0, subject = 0, length = 1, page = 0;
static bool classMode = false;
static int days[7][3];  // minutes per day (0 = six days ago, 6 = today) and subject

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
    ZeroMemory(days, sizeof(days));
    time_t now = time(nullptr);
    std::wifstream in(LogPath().c_str());
    int day, sub, minutes;
    wchar_t comma;
    while (in >> day >> comma >> sub >> comma >> minutes) {
        if (sub < 0 || sub > 2) continue;
        for (int i = 0; i < 7; i++)
            if (day == Day(now - (6 - i) * 86400)) days[i][sub] += minutes;
    }
    InvalidateRect(win, nullptr, FALSE);
}

static void Finish() {
    if (!endAt) return;
    int minutes = (int)((std::min(time(nullptr), endAt) - startAt) / 60);
    std::wofstream out(LogPath().c_str(), std::ios::app);
    out << Day(startAt) << L',' << current << L',' << minutes << L'\n';
    out.close();
    startAt = endAt = 0;
    classMode = false;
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
    current = subject;
    startAt = time(nullptr);
    endAt = startAt + LENGTHS[length] * 60;
    InvalidateRect(win, nullptr, FALSE);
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

// Layout (window client area is 820 x 540)
static RECT R(int x, int y, int w, int h) { return RECT{x, y, x + w, y + h}; }
static RECT NavRect(int i) { return R(14, 90 + i * 52, 152, 42); }
static RECT SubjectRect(int i) { return R(210 + i * 196, 190, 184, 40); }
static RECT LengthRect(int i) { return R(210 + i * 117, 244, 108, 36); }
static const RECT START = R(210, 300, 282, 46), STOP = R(504, 300, 282, 46), JOIN = R(630, 404, 156, 40);

static void Box(Graphics& g, RectF r, Color a, Color b, float radius = 12) {
    if (r.Height < 1 || r.Width < 1) return;
    float d = std::min(radius * 2, std::min(r.Width, r.Height));
    GraphicsPath p;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
    LinearGradientBrush brush(RectF(r.X - 1, r.Y, r.Width + 2, r.Height), a, b, LinearGradientModeHorizontal);
    g.FillPath(&brush, &p);
}

static RectF F(const RECT& r) {
    return RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
}

static void Label(Graphics& g, const std::wstring& s, RectF r, float size, Color color,
                  StringAlignment align = StringAlignmentCenter, int style = FontStyleRegular) {
    Font font(L"Segoe UI", size, style, UnitPixel);
    SolidBrush brush(color);
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(s.c_str(), -1, &font, r, &format, &brush);
}

static void Button(Graphics& g, const RECT& r, const wchar_t* text, bool on) {
    Box(g, F(r), on ? SUBJECT_COLOR[0] : CARD, on ? SUBJECT_COLOR[1] : CARD);
    Label(g, text, F(r), 15, INK);
}

static void Draw(Graphics& g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(BG);
    SolidBrush side(SIDE);
    g.FillRectangle(&side, 0, 0, 180, 540);
    Label(g, L"Study Focus", RectF(0, 22, 180, 30), 21, INK, StringAlignmentCenter, FontStyleBold);
    Label(g, L"by Gr8Meow", RectF(0, 50, 180, 20), 12, MUTED);
    Button(g, NavRect(0), L"Timer", page == 0);
    Button(g, NavRect(1), L"Charts", page == 1);

    int today = days[6][0] + days[6][1] + days[6][2];
    time_t now = time(nullptr);
    tm d{};
    localtime_s(&d, &now);
    int target = (d.tm_wday == 6 ? 7 : d.tm_wday == 0 ? 5 : 4) * 60;

    if (page == 0) {
        int left = endAt ? (int)std::max<time_t>(0, endAt - now) : LENGTHS[length] * 60;
        wchar_t t[16];
        swprintf_s(t, L"%02d:%02d", left / 60, left % 60);
        Box(g, RectF(210, 24, 576, 150), CARD, CARD, 18);
        Label(g, t, RectF(210, 30, 576, 100), 72, INK, StringAlignmentCenter, FontStyleBold);
        Label(g, endAt ? SUBJECTS[current] : L"Ready", RectF(210, 130, 576, 30), 15, MUTED);
        for (int i = 0; i < 3; i++) Button(g, SubjectRect(i), SUBJECTS[i], subject == i);
        for (int i = 0; i < 5; i++) Button(g, LengthRect(i), (std::to_wstring(LENGTHS[i]) + L" min").c_str(), length == i);
        Button(g, START, L"Start studying", true);
        Button(g, STOP, L"Stop session", false);
        Label(g, L"YouTube class link", RectF(210, 374, 300, 24), 13, MUTED, StringAlignmentNear);
        Box(g, RectF(210, 404, 408, 40), CARD, CARD, 10);
        Button(g, JOIN, L"Join class", true);
        Label(g, L"Today: " + Hours(today) + L" of " + Hours(target), RectF(210, 462, 576, 24), 14, INK, StringAlignmentNear);
        Box(g, RectF(210, 494, 576, 12), CARD, CARD, 6);
        Box(g, RectF(210, 494, 576 * std::min(1.0f, today / (float)target), 12), SUBJECT_COLOR[0], SUBJECT_COLOR[2], 6);
        return;
    }

    // Last 7 days, stacked by subject
    Box(g, RectF(210, 24, 576, 300), CARD, CARD, 18);
    Label(g, L"Last 7 days", RectF(230, 36, 300, 28), 17, INK, StringAlignmentNear, FontStyleBold);
    int most = 60, week[3] = {0, 0, 0};
    for (int i = 0; i < 7; i++) {
        most = std::max(most, days[i][0] + days[i][1] + days[i][2]);
        for (int s = 0; s < 3; s++) week[s] += days[i][s];
    }
    const wchar_t* names[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    for (int i = 0; i < 7; i++) {
        float x = 236.0f + i * 77, bottom = 290;
        int total = 0;
        for (int s = 0; s < 3; s++) {
            float h = days[i][s] * 185.0f / most;
            bottom -= h;
            total += days[i][s];
            Box(g, RectF(x, bottom, 44, h), SUBJECT_COLOR[s], SUBJECT_COLOR[s], 3);
        }
        if (total) Label(g, Hours(total), RectF(x - 16, bottom - 22, 76, 20), 11, INK);
        Label(g, names[(d.tm_wday + 1 + i) % 7], RectF(x - 10, 296, 64, 20), 12, MUTED);
    }
    // Subject balance
    Box(g, RectF(210, 340, 576, 176), CARD, CARD, 18);
    Label(g, L"Subject balance (7 days)", RectF(230, 350, 400, 28), 17, INK, StringAlignmentNear, FontStyleBold);
    int all = week[0] + week[1] + week[2];
    for (int s = 0; s < 3; s++) {
        float y = 394.0f + s * 38;
        int percent = all ? week[s] * 100 / all : 0;
        Label(g, SUBJECTS[s], RectF(230, y, 100, 20), 14, INK, StringAlignmentNear);
        Box(g, RectF(340, y + 4, 310, 12), BG, BG, 6);
        Box(g, RectF(340, y + 4, 310 * percent / 100.0f, 12), SUBJECT_COLOR[s], SUBJECT_COLOR[s], 6);
        Label(g, std::to_wstring(percent) + L"%  " + Hours(week[s]), RectF(656, y, 120, 20), 12, MUTED, StringAlignmentNear);
    }
}

static bool Hit(const RECT& r, POINT p) { return PtInRect(&r, p) != 0; }

static void Click(POINT p) {
    for (int i = 0; i < 2; i++)
        if (Hit(NavRect(i), p)) page = i;
    if (page == 0) {
        for (int i = 0; i < 3; i++)
            if (!endAt && Hit(SubjectRect(i), p)) subject = i;
        for (int i = 0; i < 5; i++)
            if (!endAt && Hit(LengthRect(i), p)) length = i;
        if (Hit(START, p)) Begin(false);
        if (Hit(JOIN, p)) Begin(true);
        if (Hit(STOP, p)) Finish();
    }
    ShowWindow(linkBox, page == 0 ? SW_SHOW : SW_HIDE);
    InvalidateRect(win, nullptr, FALSE);
}

static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        win = h;
        editBrush = CreateSolidBrush(RGB(25, 32, 68));
        linkBox = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                222, 414, 384, 20, h, nullptr, nullptr, nullptr);
        SendMessageW(linkBox, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        ShowStats();
        SetTimer(h, 1, 1000, nullptr);
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, RGB(240, 242, 255));
        SetBkColor((HDC)wp, RGB(25, 32, 68));
        return (LRESULT)editBrush;
    case WM_LBUTTONUP:
        Click(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        {
            Bitmap buffer(820, 540);
            Graphics memory(&buffer);
            Draw(memory);
            Graphics screen(dc);
            screen.DrawImage(&buffer, 0, 0, 820, 540);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        if (endAt && time(nullptr) >= endAt) {
            Finish();
            MessageBeep(MB_ICONASTERISK);
            FlashWindow(h, TRUE);
        }
        if (endAt) InvalidateRect(h, nullptr, FALSE);
        if (endAt || InZoomMeeting()) Guard();
        return 0;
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
    GdiplusStartupInput input;
    ULONG_PTR token;
    GdiplusStartup(&token, &input, nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"StudyFocus";
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT size = {0, 0, 820, 540};
    AdjustWindowRect(&size, style, FALSE);
    HWND h = CreateWindowW(L"StudyFocus", L"Study Focus", style,
                           CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top, nullptr, nullptr, inst, nullptr);
    ShowWindow(h, show);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(h, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    GdiplusShutdown(token);
    return 0;
}
