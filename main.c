#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <math.h>
#include <string.h>
#include "ids.h"
#define IDC_PCT 101
#define IDC_STATUS 102
#define IDC_BAR 103
#define IDC_LABEL 104
#define IDC_AWAKE 107
#define IDC_TEST 108
#define IDC_HIDE 109
#define IDC_NOTE 110
#define IDC_LIST 111
#define IDC_ADD 112
#define IDC_EDIT 113
#define IDC_REMOVE 114
#define IDC_STOP 201
#define ID_TRAY_OPEN 301
#define ID_TRAY_EXIT 302
#define TIMER_POLL 1
#define TIMER_FLASH 2
#define WM_TRAY (WM_APP + 1)
#define WM_SHOWMAIN (WM_APP + 98)
#define WM_QUITAPP (WM_APP + 99)
#define CLS_MAIN L"BatteryFullAlarmMain"
#define CLS_ALARM L"BatteryFullAlarmPopup"
#define APP_TITLE L"Battery Full Alarm"
#define SETTINGS_KEY L"Software\\BatteryFullAlarm"
#define SR 22050
#define POP_W 560
#define POP_H 310
#define DARK_BG RGB(32, 32, 32)
#define DARK_EDIT RGB(45, 45, 45)
#define DARK_TEXT RGB(240, 240, 240)
#define DARK_HEAD RGB(66, 66, 66)
#define MAXALARMS 10
struct Alarm {
    int level;
    BOOL enabled;
    BOOL multi;
    int clicks;
    wchar_t tone[MAX_PATH];
};
struct EditCtx {
    BOOL fixed;
    BOOL isNew;
    int level;
    BOOL multi;
    int clicks;
    wchar_t tone[MAX_PATH];
};
static HINSTANCE g_inst;
static HWND g_main, g_alarm, g_pct, g_status, g_bar, g_list, g_awake, g_stopBtn, g_btnEdit, g_btnRemove;
static HFONT g_fBase, g_fBig, g_fBold, g_fTitle, g_fText, g_fStop, g_fHead, g_fHint;
static int g_dpi = 96;
static int g_lastPct = -1;
static int g_cur = -1;
static int g_silencedUpTo = -1;
static int g_selLevel = -1;
static struct Alarm g_al[MAXALARMS];
static int g_nal;
static BOOL g_keepAwake = TRUE;
static BOOL g_hasBattery, g_lastAc;
static BOOL g_alarmActive, g_testMode, g_flashOn;
static BOOL g_quitting, g_balloonShown, g_soundFailed, g_populating, g_mci;
static NOTIFYICONDATAW g_nid;
static UINT g_msgTaskbar;
static BYTE *g_wav;
static BOOL g_dark;
static int g_clicksLeft = 1;
static int g_clicksTotal = 1;
static int g_tick;
static int g_nfPct = -1, g_nfAc = -1;
static HPOWERNOTIFY g_pnPct, g_pnAc;
static const GUID GUID_PCT = {0xA7AD8041, 0xB45A, 0x4CAE, {0x87, 0xA3, 0xEE, 0xCB, 0xB4, 0x68, 0xA9, 0xE1}};
static const GUID GUID_ACDC = {0x5D3E9A59, 0xE9D5, 0x4B00, {0xA6, 0xBD, 0xFF, 0x34, 0xFF, 0x51, 0x65, 0x48}};
static HBRUSH g_brBg, g_brEdit;
static int S(int x)
{
    return MulDiv(x, g_dpi, 96);
}
static HFONT MakeFont(int pt, int weight)
{
    int h = -MulDiv(pt, g_dpi, 72);
    return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}
static void FormatPct(int pct, wchar_t *out)
{
    if (pct < 0) {
        lstrcpyW(out, L"--");
        return;
    }
    wsprintfW(out, L"%d", pct);
    lstrcatW(out, L"%");
}
static void DisplayTone(const wchar_t *p, wchar_t *out)
{
    const wchar_t *n = p, *q;
    if (!p[0]) {
        lstrcpyW(out, L"Built-in siren");
        return;
    }
    for (q = p; *q; q++)
        if (*q == L'\\' || *q == L'/')
            n = q + 1;
    lstrcpyW(out, n);
}
static BOOL RegGetDword(HKEY k, const wchar_t *n, DWORD *v)
{
    DWORD sz = sizeof(*v), t = 0;
    return RegQueryValueExW(k, n, NULL, &t, (LPBYTE)v, &sz) == ERROR_SUCCESS && t == REG_DWORD;
}
static void RegGetStr(HKEY k, const wchar_t *n, wchar_t *out)
{
    DWORD sz = (MAX_PATH - 1) * sizeof(wchar_t), t = 0;
    out[0] = 0;
    if (RegQueryValueExW(k, n, NULL, &t, (LPBYTE)out, &sz) != ERROR_SUCCESS || t != REG_SZ)
        out[0] = 0;
    out[MAX_PATH - 1] = 0;
}
static void RegPutDword(HKEY k, const wchar_t *n, DWORD v)
{
    RegSetValueExW(k, n, 0, REG_DWORD, (LPBYTE)&v, sizeof(v));
}
static void RegPutStr(HKEY k, const wchar_t *n, const wchar_t *s)
{
    RegSetValueExW(k, n, 0, REG_SZ, (const BYTE *)s, (DWORD)((lstrlenW(s) + 1) * sizeof(wchar_t)));
}
static void Log(const wchar_t *msg)
{
    wchar_t path[MAX_PATH], line[512];
    char u8[1600];
    SYSTEMTIME st;
    HANDLE f;
    int n;
    DWORD wr;
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH - 32))
        return;
    lstrcatW(path, L"\\BatteryFullAlarm");
    CreateDirectoryW(path, NULL);
    lstrcatW(path, L"\\log.txt");
    f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    GetLocalTime(&st);
    wsprintfW(line, L"%04d-%02d-%02d %02d:%02d:%02d  ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    lstrcpynW(line + lstrlenW(line), msg, 400);
    lstrcatW(line, L"\r\n");
    n = WideCharToMultiByte(CP_UTF8, 0, line, -1, u8, sizeof(u8), NULL, NULL);
    if (n > 1)
        WriteFile(f, u8, (DWORD)(n - 1), &wr, NULL);
    CloseHandle(f);
}
static void LogTrim(void)
{
    wchar_t path[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH - 32))
        return;
    lstrcatW(path, L"\\BatteryFullAlarm\\log.txt");
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &d) && d.nFileSizeLow > 65536)
        DeleteFileW(path);
}
static void LoadSettings(void)
{
    HKEY k;
    DWORD v, lv, en;
    int i, n;
    wchar_t nm[32];
    ZeroMemory(g_al, sizeof(g_al));
    g_al[0].level = 100;
    g_al[0].enabled = TRUE;
    g_al[0].multi = TRUE;
    g_al[0].clicks = 3;
    g_nal = 1;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) {
        g_al[1].level = 80;
        g_al[1].enabled = TRUE;
        g_al[1].clicks = 3;
        g_nal = 2;
        return;
    }
    if (RegGetDword(k, L"KeepAwake", &v))
        g_keepAwake = v ? TRUE : FALSE;
    RegGetStr(k, L"FullTone", g_al[0].tone);
    if (RegGetDword(k, L"FullMulti", &v))
        g_al[0].multi = v ? TRUE : FALSE;
    if (RegGetDword(k, L"FullClicks", &v) && v >= 2 && v <= 99)
        g_al[0].clicks = (int)v;
    if (RegGetDword(k, L"AlarmCount", &v)) {
        n = (int)v;
        if (n > MAXALARMS - 1)
            n = MAXALARMS - 1;
        for (i = 0; i < n; i++) {
            lv = 0;
            en = 1;
            wsprintfW(nm, L"A%dLevel", i);
            if (!RegGetDword(k, nm, &lv) || lv < 30 || lv > 99)
                continue;
            wsprintfW(nm, L"A%dEnabled", i);
            if (!RegGetDword(k, nm, &en))
                en = 1;
            g_al[g_nal].level = (int)lv;
            g_al[g_nal].enabled = en ? TRUE : FALSE;
            g_al[g_nal].multi = FALSE;
            g_al[g_nal].clicks = 3;
            wsprintfW(nm, L"A%dMulti", i);
            if (RegGetDword(k, nm, &en))
                g_al[g_nal].multi = en ? TRUE : FALSE;
            wsprintfW(nm, L"A%dClicks", i);
            if (RegGetDword(k, nm, &en) && en >= 2 && en <= 99)
                g_al[g_nal].clicks = (int)en;
            wsprintfW(nm, L"A%dTone", i);
            RegGetStr(k, nm, g_al[g_nal].tone);
            g_nal++;
        }
    } else {
        v = 80;
        RegGetDword(k, L"Threshold", &v);
        if (v < 30 || v > 99)
            v = 80;
        g_al[1].level = (int)v;
        g_al[1].enabled = TRUE;
        g_al[1].clicks = 3;
        g_nal = 2;
    }
    RegCloseKey(k);
}
static void SaveSettings(void)
{
    HKEY k;
    int i;
    wchar_t nm[32];
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS)
        return;
    RegPutDword(k, L"KeepAwake", g_keepAwake ? 1 : 0);
    RegPutStr(k, L"FullTone", g_al[0].tone);
    RegPutDword(k, L"FullMulti", g_al[0].multi ? 1 : 0);
    RegPutDword(k, L"FullClicks", (DWORD)g_al[0].clicks);
    RegPutDword(k, L"AlarmCount", (DWORD)(g_nal - 1));
    for (i = 1; i < g_nal; i++) {
        wsprintfW(nm, L"A%dLevel", i - 1);
        RegPutDword(k, nm, (DWORD)g_al[i].level);
        wsprintfW(nm, L"A%dEnabled", i - 1);
        RegPutDword(k, nm, g_al[i].enabled ? 1 : 0);
        wsprintfW(nm, L"A%dMulti", i - 1);
        RegPutDword(k, nm, g_al[i].multi ? 1 : 0);
        wsprintfW(nm, L"A%dClicks", i - 1);
        RegPutDword(k, nm, (DWORD)g_al[i].clicks);
        wsprintfW(nm, L"A%dTone", i - 1);
        RegPutStr(k, nm, g_al[i].tone);
    }
    RegCloseKey(k);
}
static void SortAlarms(void)
{
    int i, j;
    struct Alarm t;
    for (i = 2; i < g_nal; i++) {
        t = g_al[i];
        j = i - 1;
        while (j >= 1 && g_al[j].level > t.level) {
            g_al[j + 1] = g_al[j];
            j--;
        }
        g_al[j + 1] = t;
    }
}
static void BuildAlarmWav(void)
{
    const int segs = 4;
    int perSeg = SR / 4;
    int n = perSeg * segs;
    DWORD dataBytes = (DWORD)n * 2;
    DWORD total = 44 + dataBytes;
    int s, i, edge = SR / 200;
    short *pcm;
    g_wav = (BYTE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total);
    if (!g_wav)
        return;
    CopyMemory(g_wav, "RIFF", 4);
    *(DWORD *)(g_wav + 4) = total - 8;
    CopyMemory(g_wav + 8, "WAVEfmt ", 8);
    *(DWORD *)(g_wav + 16) = 16;
    *(WORD *)(g_wav + 20) = 1;
    *(WORD *)(g_wav + 22) = 1;
    *(DWORD *)(g_wav + 24) = SR;
    *(DWORD *)(g_wav + 28) = SR * 2;
    *(WORD *)(g_wav + 32) = 2;
    *(WORD *)(g_wav + 34) = 16;
    CopyMemory(g_wav + 36, "data", 4);
    *(DWORD *)(g_wav + 40) = dataBytes;
    pcm = (short *)(g_wav + 44);
    for (s = 0; s < segs; s++) {
        double f = (s % 2 == 0) ? 1000.0 : 1500.0;
        for (i = 0; i < perSeg; i++) {
            double x = 2.0 * 3.14159265358979 * f * (double)i / (double)SR;
            double v = 0.75 * sin(x) + 0.25 * sin(3.0 * x);
            double env = 1.0;
            if (i < edge)
                env = (double)i / (double)edge;
            else if (i > perSeg - edge)
                env = (double)(perSeg - i) / (double)edge;
            pcm[s * perSeg + i] = (short)(v * env * 0.95 * 32767.0);
        }
    }
}
static BOOL IsWavPath(const wchar_t *p)
{
    int n = lstrlenW(p);
    return n >= 4 && lstrcmpiW(p + n - 4, L".wav") == 0;
}
static void StopSound(void)
{
    PlaySoundW(NULL, NULL, 0);
    if (g_mci) {
        mciSendStringW(L"stop bfa", NULL, 0, NULL);
        mciSendStringW(L"close bfa", NULL, 0, NULL);
        g_mci = FALSE;
    }
}
static BOOL StartSound(const wchar_t *path, BOOL loop)
{
    DWORD fl;
    wchar_t cmd[MAX_PATH + 64];
    StopSound();
    if (waveOutGetNumDevs() == 0)
        return FALSE;
    if (path && path[0]) {
        if (IsWavPath(path)) {
            fl = SND_FILENAME | SND_ASYNC | SND_NODEFAULT;
            if (loop)
                fl |= SND_LOOP;
            if (PlaySoundW(path, NULL, fl))
                return TRUE;
        } else {
            wsprintfW(cmd, L"open \"%s\" alias bfa", path);
            if (mciSendStringW(cmd, NULL, 0, NULL) == 0) {
                g_mci = TRUE;
                if (mciSendStringW(L"play bfa", NULL, 0, NULL) == 0)
                    return TRUE;
                StopSound();
            }
        }
    }
    fl = SND_MEMORY | SND_ASYNC | SND_NODEFAULT;
    if (loop)
        fl |= SND_LOOP;
    return PlaySoundW((LPCWSTR)g_wav, NULL, fl);
}
static void KeepMciLooping(void)
{
    wchar_t b[32];
    if (!g_mci)
        return;
    b[0] = 0;
    mciSendStringW(L"status bfa mode", b, 32, NULL);
    if (lstrcmpiW(b, L"stopped") == 0)
        mciSendStringW(L"play bfa from 0", NULL, 0, NULL);
}
static void UpdateExecState(void)
{
    EXECUTION_STATE f = ES_CONTINUOUS;
    if (g_alarmActive)
        f |= ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED;
    else if (g_keepAwake && g_lastAc && g_hasBattery && g_silencedUpTo < 100)
        f |= ES_SYSTEM_REQUIRED;
    SetThreadExecutionState(f);
}
static void WakeDisplay(void)
{
    mouse_event(MOUSEEVENTF_MOVE, 1, 0, 0, 0);
    mouse_event(MOUSEEVENTF_MOVE, (DWORD)-1, 0, 0, 0);
}
static void UpdateTray(void)
{
    wchar_t p[32];
    if (!g_nid.hWnd)
        return;
    FormatPct(g_lastPct, p);
    lstrcpyW(g_nid.szTip, APP_TITLE);
    lstrcatW(g_nid.szTip, L"\nBattery ");
    lstrcatW(g_nid.szTip, p);
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}
static int ClicksFor(int idx)
{
    if (idx < 0 || idx >= g_nal || !g_al[idx].multi || g_al[idx].clicks < 2)
        return 1;
    return g_al[idx].clicks;
}
static void StartAlarm(int idx, BOOL test)
{
    if (g_alarmActive)
        return;
    g_alarmActive = TRUE;
    g_testMode = test;
    g_cur = idx;
    g_clicksTotal = ClicksFor(idx);
    g_clicksLeft = g_clicksTotal;
    g_flashOn = TRUE;
    g_tick = 0;
    UpdateExecState();
    WakeDisplay();
    InvalidateRect(g_alarm, NULL, FALSE);
    SetWindowPos(g_alarm, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(g_alarm, TIMER_FLASH, 250, NULL);
    g_soundFailed = !StartSound(g_al[idx].tone, TRUE);
    {
        wchar_t lb[160];
        wsprintfW(lb, L"ALARM start level=%d test=%d sound=%s", g_al[idx].level, (int)test, g_soundFailed ? L"FAILED" : L"ok");
        Log(lb);
    }
}
static void SwitchAlarm(int idx)
{
    g_cur = idx;
    g_clicksTotal = ClicksFor(idx);
    g_clicksLeft = g_clicksTotal;
    g_soundFailed = !StartSound(g_al[idx].tone, TRUE);
    InvalidateRect(g_alarm, NULL, FALSE);
}
static void StopAlarm(BOOL byUser)
{
    int p;
    if (!g_alarmActive)
        return;
    g_alarmActive = FALSE;
    StopSound();
    KillTimer(g_alarm, TIMER_FLASH);
    ShowWindow(g_alarm, SW_HIDE);
    if (byUser && !g_testMode) {
        p = g_lastPct < 0 ? 100 : g_lastPct;
        if (p > g_silencedUpTo)
            g_silencedUpTo = p;
    }
    g_testMode = FALSE;
    g_cur = -1;
    UpdateExecState();
}
static void Poll(void)
{
    SYSTEM_POWER_STATUS s;
    wchar_t buf[64];
    BOOL ac, ok;
    int pct, state, i, best = -1;
    static int shownPct = -2;
    static int shownState = -1;
    if (!GetSystemPowerStatus(&s))
        return;
#ifdef TEST_UNKNOWN
    s.ACLineStatus = 255;
    s.BatteryFlag = 255;
    s.BatteryLifePercent = 255;
#endif
    pct = (s.BatteryLifePercent <= 100) ? (int)s.BatteryLifePercent : -1;
    if (pct < 0 && g_nfPct >= 0)
        pct = g_nfPct;
    if (s.BatteryFlag == 255)
        g_hasBattery = (pct >= 0);
    else
        g_hasBattery = !(s.BatteryFlag & 128);
    ac = (s.ACLineStatus == 1) || (s.ACLineStatus == 255 && s.BatteryFlag != 255 && (s.BatteryFlag & 8) != 0);
    if (s.ACLineStatus == 255 && g_nfAc >= 0)
        ac = (g_nfAc == 0);
    {
        static int r0 = -9, r1 = -9, r2 = -9, r3 = -9, r4 = -9, r5 = -9;
        if (r0 != s.ACLineStatus || r1 != s.BatteryFlag || r2 != s.BatteryLifePercent || r3 != g_nfPct || r4 != g_nfAc || r5 != (int)g_hasBattery) {
            wchar_t lb[200];
            wsprintfW(lb, L"power raw ac=%d flag=%d pct=%d | notif pct=%d ac=%d | using ac=%d pct=%d battery=%d",
                      (int)s.ACLineStatus, (int)s.BatteryFlag, (int)s.BatteryLifePercent, g_nfPct, g_nfAc, (int)ac, pct, (int)g_hasBattery);
            Log(lb);
            r0 = s.ACLineStatus;
            r1 = s.BatteryFlag;
            r2 = s.BatteryLifePercent;
            r3 = g_nfPct;
            r4 = g_nfAc;
            r5 = (int)g_hasBattery;
        }
    }
    g_lastAc = ac;
    g_lastPct = pct;
    if (!ac) {
        g_silencedUpTo = -1;
        if (g_alarmActive)
            StopAlarm(FALSE);
    } else {
        if (g_hasBattery && pct >= 0) {
            for (i = 0; i < g_nal; i++) {
                if (g_al[i].enabled && pct >= g_al[i].level && g_al[i].level > g_silencedUpTo &&
                    (best < 0 || g_al[i].level > g_al[best].level))
                    best = i;
            }
        }
        if (g_alarmActive) {
            if (!g_testMode) {
                ok = g_cur >= 0 && g_cur < g_nal && g_al[g_cur].enabled && pct >= g_al[g_cur].level &&
                     g_al[g_cur].level > g_silencedUpTo;
                if (best >= 0 && (!ok || g_al[best].level > g_al[g_cur].level))
                    SwitchAlarm(best);
                else if (!ok)
                    StopAlarm(FALSE);
            }
        } else if (best >= 0) {
            StartAlarm(best, FALSE);
        }
    }
    state = !g_hasBattery ? 0 : (ac ? ((s.BatteryFlag & 8) ? 2 : 1) : 3);
    if (shownPct != pct) {
        FormatPct(pct, buf);
        SetWindowTextW(g_pct, buf);
        SendMessageW(g_bar, PBM_SETPOS, (WPARAM)(pct < 0 ? 0 : pct), 0);
        shownPct = pct;
        UpdateTray();
    }
    if (shownState != state) {
        const wchar_t *txt = L"Running on battery";
        if (state == 0)
            txt = L"No battery detected";
        else if (state == 1)
            txt = L"Charger connected";
        else if (state == 2)
            txt = L"Charger connected, charging";
        SetWindowTextW(g_status, txt);
        shownState = state;
    }
    if (g_alarmActive)
        InvalidateRect(g_alarm, NULL, FALSE);
    UpdateExecState();
}
static void ShowMain(void)
{
    ShowWindow(g_main, IsIconic(g_main) ? SW_RESTORE : SW_SHOWNORMAL);
    SetForegroundWindow(g_main);
}
static void HideToTray(void)
{
    ShowWindow(g_main, SW_HIDE);
    if (!g_balloonShown) {
        NOTIFYICONDATAW n = g_nid;
        n.uFlags = NIF_INFO;
        n.dwInfoFlags = NIIF_INFO;
        lstrcpyW(n.szInfoTitle, APP_TITLE);
        lstrcpyW(n.szInfo, L"Still running in the tray. Alarms will sound when their levels are reached.");
        Shell_NotifyIconW(NIM_MODIFY, &n);
        g_balloonShown = TRUE;
    }
}
static void AddTray(HWND h)
{
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = h;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    lstrcpyW(g_nid.szTip, APP_TITLE);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}
static HWND Mk(HWND parent, const wchar_t *cls, const wchar_t *txt, DWORD style, int x, int y, int w, int h, int id, HFONT f)
{
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                             parent, (HMENU)(INT_PTR)id, g_inst, NULL);
    if (f)
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    return c;
}
static DWORD OsBuild(void)
{
    OSVERSIONINFOW vi;
    LONG (WINAPI *fn)(OSVERSIONINFOW *);
    fn = (LONG (WINAPI *)(OSVERSIONINFOW *))(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    ZeroMemory(&vi, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (!fn || fn(&vi) != 0)
        return 0;
    return vi.dwBuildNumber;
}
static BOOL SystemIsDark(void)
{
    HKEY k;
    DWORD v = 1, sz = sizeof(v);
    if (OsBuild() < 18362)
        return FALSE;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegQueryValueExW(k, L"AppsUseLightTheme", NULL, NULL, (LPBYTE)&v, &sz);
        RegCloseKey(k);
    }
    return v == 0;
}
static void RefreshDarkState(void)
{
    g_dark = SystemIsDark();
    if (g_brBg) {
        DeleteObject(g_brBg);
        g_brBg = NULL;
    }
    if (g_brEdit) {
        DeleteObject(g_brEdit);
        g_brEdit = NULL;
    }
    if (g_dark) {
        g_brBg = CreateSolidBrush(DARK_BG);
        g_brEdit = CreateSolidBrush(DARK_EDIT);
    }
}
static LRESULT CALLBACK ListSub(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    (void)ref;
    if (m == WM_NOTIFY && g_dark) {
        LPNMHDR nh = (LPNMHDR)l;
        HWND hd = ListView_GetHeader(h);
        if (hd && nh->hwndFrom == hd && nh->code == NM_CUSTOMDRAW) {
            LPNMCUSTOMDRAW cd = (LPNMCUSTOMDRAW)l;
            if (cd->dwDrawStage == CDDS_PREPAINT) {
                HBRUSH b = CreateSolidBrush(DARK_HEAD);
                FillRect(cd->hdc, &cd->rc, b);
                DeleteObject(b);
                return CDRF_NOTIFYITEMDRAW;
            }
            if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
                wchar_t t[64];
                HDITEMW it;
                RECT r = cd->rc;
                RECT sep = cd->rc;
                RECT line = cd->rc;
                HBRUSH b = CreateSolidBrush(DARK_HEAD);
                HBRUSH sb = CreateSolidBrush(RGB(120, 120, 120));
                HBRUSH ab = CreateSolidBrush(RGB(52, 199, 89));
                FillRect(cd->hdc, &r, b);
                sep.left = sep.right - 1;
                sep.top += 4;
                sep.bottom -= 4;
                FillRect(cd->hdc, &sep, sb);
                line.top = line.bottom - 2;
                FillRect(cd->hdc, &line, ab);
                DeleteObject(b);
                DeleteObject(sb);
                DeleteObject(ab);
                t[0] = 0;
                ZeroMemory(&it, sizeof(it));
                it.mask = HDI_TEXT;
                it.pszText = t;
                it.cchTextMax = 64;
                SendMessageW(hd, HDM_GETITEMW, (WPARAM)cd->dwItemSpec, (LPARAM)&it);
                SetBkMode(cd->hdc, TRANSPARENT);
                SetTextColor(cd->hdc, RGB(255, 255, 255));
                SelectObject(cd->hdc, g_fHead);
                r.left += S(8);
                DrawTextW(cd->hdc, t, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
                return CDRF_SKIPDEFAULT;
            }
        }
    }
    return DefSubclassProc(h, m, w, l);
}
static BOOL CALLBACK ThemeChild(HWND c, LPARAM l)
{
    BOOL d = (BOOL)l;
    wchar_t cn[40];
    COLORREF bk = d ? DARK_EDIT : (COLORREF)GetSysColor(COLOR_WINDOW);
    COLORREF fg = d ? DARK_TEXT : (COLORREF)GetSysColor(COLOR_WINDOWTEXT);
    GetClassNameW(c, cn, 40);
    if (!lstrcmpiW(cn, L"Button") || !lstrcmpiW(cn, L"msctls_updown32")) {
        SetWindowTheme(c, d ? L"DarkMode_Explorer" : NULL, NULL);
    } else if (!lstrcmpiW(cn, L"Edit")) {
        SetWindowTheme(c, d ? L"DarkMode_CFD" : NULL, NULL);
    } else if (!lstrcmpiW(cn, WC_LISTVIEWW)) {
        HWND hd = ListView_GetHeader(c);
        SetWindowTheme(c, d ? L"DarkMode_Explorer" : NULL, NULL);
        if (hd)
            SetWindowTheme(hd, d ? L"DarkMode_ItemsView" : NULL, NULL);
        SetWindowSubclass(c, ListSub, 2, 0);
        if (hd)
            InvalidateRect(hd, NULL, TRUE);
        ListView_SetBkColor(c, bk);
        ListView_SetTextBkColor(c, bk);
        ListView_SetTextColor(c, fg);
        InvalidateRect(c, NULL, TRUE);
    } else if (!lstrcmpiW(cn, PROGRESS_CLASSW)) {
        if (d) {
            SetWindowTheme(c, L"", L"");
            SendMessageW(c, PBM_SETBKCOLOR, 0, (LPARAM)RGB(64, 64, 64));
            SendMessageW(c, PBM_SETBARCOLOR, 0, (LPARAM)RGB(52, 199, 89));
        } else {
            SetWindowTheme(c, NULL, NULL);
            SendMessageW(c, PBM_SETBKCOLOR, 0, (LPARAM)CLR_DEFAULT);
            SendMessageW(c, PBM_SETBARCOLOR, 0, (LPARAM)CLR_DEFAULT);
        }
    }
    return TRUE;
}
static void ThemeWindow(HWND top)
{
    BOOL d = g_dark;
    DwmSetWindowAttribute(top, 20, &d, sizeof(d));
    DwmSetWindowAttribute(top, 19, &d, sizeof(d));
    EnumChildWindows(top, ThemeChild, (LPARAM)g_dark);
    RedrawWindow(top, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
static COLORREF Mix(COLORREF a, COLORREF b, int pct)
{
    return RGB(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * pct / 100,
               GetGValue(a) + (GetGValue(b) - GetGValue(a)) * pct / 100,
               GetBValue(a) + (GetBValue(b) - GetBValue(a)) * pct / 100);
}
static void VGrad(HDC dc, int l, int t, int r, int b, COLORREF c1, COLORREF c2)
{
    TRIVERTEX v[2];
    GRADIENT_RECT gr;
    if (b <= t || r <= l)
        return;
    v[0].x = l;
    v[0].y = t;
    v[0].Red = (COLOR16)(GetRValue(c1) << 8);
    v[0].Green = (COLOR16)(GetGValue(c1) << 8);
    v[0].Blue = (COLOR16)(GetBValue(c1) << 8);
    v[0].Alpha = 0;
    v[1].x = r;
    v[1].y = b;
    v[1].Red = (COLOR16)(GetRValue(c2) << 8);
    v[1].Green = (COLOR16)(GetGValue(c2) << 8);
    v[1].Blue = (COLOR16)(GetBValue(c2) << 8);
    v[1].Alpha = 0;
    gr.UpperLeft = 0;
    gr.LowerRight = 1;
    GradientFill(dc, v, 2, &gr, 1, GRADIENT_FILL_RECT_V);
}
static void Draw3DButton(HDC dc, RECT r, const wchar_t *txt, HFONT f, COLORREF c1, COLORREF c2,
                         COLORREF edge, COLORREF fg, BOOL pressed, BOOL disabled, BOOL focus, int rad)
{
    int sv = SaveDC(dc);
    int midY = r.top + (r.bottom - r.top) / 2;
    COLORREF mid, a, b;
    HRGN rg;
    HPEN pen, op;
    HGDIOBJ ob;
    RECT tr = r;
    if (pressed) {
        a = c2;
        b = c1;
    } else {
        a = c1;
        b = c2;
    }
    mid = Mix(a, b, 50);
    rg = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
    SelectClipRgn(dc, rg);
    if (disabled) {
        VGrad(dc, r.left, r.top, r.right, r.bottom, a, b);
    } else {
        VGrad(dc, r.left, r.top, r.right, midY, a, mid);
        VGrad(dc, r.left, midY, r.right, r.bottom, Mix(mid, RGB(0, 0, 0), 8), b);
    }
    SelectClipRgn(dc, NULL);
    DeleteObject(rg);
    if (!disabled && !pressed) {
        pen = CreatePen(PS_SOLID, 1, Mix(a, RGB(255, 255, 255), 70));
        op = (HPEN)SelectObject(dc, pen);
        ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, rad, rad);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(pen);
    }
    pen = CreatePen(PS_SOLID, 1, edge);
    op = (HPEN)SelectObject(dc, pen);
    ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, f);
    if (pressed)
        OffsetRect(&tr, 1, 2);
    if (!disabled && !pressed) {
        RECT sh = tr;
        OffsetRect(&sh, 0, 1);
        SetTextColor(dc, Mix(b, RGB(0, 0, 0), 35));
        DrawTextW(dc, txt, -1, &sh, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SetTextColor(dc, fg);
    DrawTextW(dc, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (focus) {
        RECT fr = r;
        InflateRect(&fr, -4, -4);
        DrawFocusRect(dc, &fr);
    }
    RestoreDC(dc, sv);
}
static void GetStopRect(RECT *r)
{
    int bw = S(320), bh = S(96);
    r->left = (S(POP_W) - bw) / 2;
    r->top = S(180);
    r->right = r->left + bw;
    r->bottom = r->top + bh;
}
static void PopupBackdrop(HDC dc)
{
    int W = S(POP_W), H = S(POP_H), i;
    RECT sr, fr;
    HBRUSH wb, sb;
    HPEN pen, op;
    HGDIOBJ ob;
    int rad = S(22);
    if (g_flashOn)
        VGrad(dc, 0, 0, W, H, RGB(228, 22, 22), RGB(22, 0, 0));
    else
        VGrad(dc, 0, 0, W, H, RGB(150, 8, 8), RGB(10, 0, 0));
    fr.left = 0;
    fr.top = 0;
    fr.right = W;
    fr.bottom = H;
    wb = CreateSolidBrush(RGB(255, 255, 255));
    for (i = 0; i < 3; i++) {
        FrameRect(dc, &fr, wb);
        InflateRect(&fr, -1, -1);
    }
    DeleteObject(wb);
    GetStopRect(&sr);
    OffsetRect(&sr, 0, S(7));
    sb = CreateSolidBrush(RGB(12, 0, 0));
    pen = CreatePen(PS_SOLID, 1, RGB(12, 0, 0));
    op = (HPEN)SelectObject(dc, pen);
    ob = SelectObject(dc, sb);
    RoundRect(dc, sr.left, sr.top, sr.right, sr.bottom, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    DeleteObject(sb);
}
static LRESULT CALLBACK StopSub(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    (void)ref;
    if (m == WM_LBUTTONDBLCLK)
        m = WM_LBUTTONDOWN;
    return DefSubclassProc(h, m, w, l);
}
static LRESULT CALLBACK AlarmProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE: {
        RECT sr;
        GetStopRect(&sr);
        g_stopBtn = CreateWindowExW(0, L"BUTTON", L"STOP ALARM", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                    sr.left, sr.top, sr.right - sr.left, sr.bottom - sr.top, h, (HMENU)(INT_PTR)IDC_STOP, g_inst, NULL);
        SetWindowSubclass(g_stopBtn, StopSub, 1, 0);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        HDC md;
        HBITMAP bmp, ob;
        RECT rc, t1, t2, t3, bn;
        wchar_t buf[128], num[16];
        const wchar_t *title;
        BOOL full = (g_cur >= 0 && g_cur < g_nal && g_al[g_cur].level >= 100);
        GetClientRect(h, &rc);
        md = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        ob = (HBITMAP)SelectObject(md, bmp);
        PopupBackdrop(md);
        SetBkMode(md, TRANSPARENT);
        title = g_testMode ? L"TEST ALARM" : (full ? L"BATTERY FULL" : L"BATTERY LIMIT REACHED");
        t1.left = S(20);
        t1.top = S(16);
        t1.right = rc.right - S(20);
        t1.bottom = S(70);
        SelectObject(md, g_fTitle);
        OffsetRect(&t1, S(2), S(2));
        SetTextColor(md, RGB(0, 0, 0));
        DrawTextW(md, title, -1, &t1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        OffsetRect(&t1, -S(2), -S(2));
        SetTextColor(md, RGB(255, 255, 255));
        DrawTextW(md, title, -1, &t1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        FormatPct(g_lastPct, num);
        lstrcpyW(buf, L"Battery is at ");
        lstrcatW(buf, num);
        lstrcatW(buf, g_testMode ? L"." : L". Unplug the charger now.");
        t2.left = S(20);
        t2.top = S(72);
        t2.right = rc.right - S(20);
        t2.bottom = S(108);
        SelectObject(md, g_fText);
        DrawTextW(md, buf, -1, &t2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (g_alarmActive && g_clicksTotal > 1 && g_clicksLeft >= 1) {
            const wchar_t *hint = L"PRESS 1 MORE TIME";
            wchar_t hbuf[64];
            BOOL on = (g_tick & 1) == 0;
            COLORREF fill = on ? RGB(255, 214, 0) : RGB(20, 0, 0);
            COLORREF txt = on ? RGB(110, 0, 0) : RGB(255, 214, 0);
            COLORREF line = on ? RGB(255, 255, 255) : RGB(255, 214, 0);
            HBRUSH hb = CreateSolidBrush(fill);
            HPEN hp = CreatePen(PS_SOLID, S(3), line);
            HPEN op = (HPEN)SelectObject(md, hp);
            HGDIOBJ obr = SelectObject(md, hb);
            if (g_clicksLeft >= g_clicksTotal) {
                wsprintfW(hbuf, L"PRESS STOP %d TIMES TO SILENCE", g_clicksLeft);
                hint = hbuf;
            } else if (g_clicksLeft >= 2) {
                wsprintfW(hbuf, L"PRESS %d MORE TIMES", g_clicksLeft);
                hint = hbuf;
            }
            bn.left = S(50);
            bn.top = S(118);
            bn.right = rc.right - S(50);
            bn.bottom = S(162);
            RoundRect(md, bn.left, bn.top, bn.right, bn.bottom, S(16), S(16));
            SelectObject(md, obr);
            SelectObject(md, op);
            DeleteObject(hb);
            DeleteObject(hp);
            t3 = bn;
            SelectObject(md, g_fHint);
            SetTextColor(md, txt);
            DrawTextW(md, hint, -1, &t3, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, ob);
        DeleteObject(bmp);
        DeleteDC(md);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT d = (LPDRAWITEMSTRUCT)l;
        if (d->CtlID == IDC_STOP) {
            BOOL pressed = (d->itemState & ODS_SELECTED) != 0;
            RECT br;
            POINT org;
            GetWindowRect(g_stopBtn, &br);
            MapWindowPoints(NULL, h, (LPPOINT)&br, 2);
            SetViewportOrgEx(d->hDC, -br.left, -br.top, &org);
            PopupBackdrop(d->hDC);
            SetViewportOrgEx(d->hDC, org.x, org.y, NULL);
            Draw3DButton(d->hDC, d->rcItem, L"STOP ALARM", g_fStop, RGB(255, 255, 255), RGB(196, 196, 204),
                         RGB(70, 0, 0), RGB(160, 0, 0), pressed, FALSE, FALSE, S(22));
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDC_STOP && HIWORD(w) == BN_CLICKED) {
            if (g_clicksLeft > 1) {
                g_clicksLeft--;
                InvalidateRect(h, NULL, FALSE);
            } else {
                StopAlarm(TRUE);
            }
        }
        return 0;
    case WM_TIMER:
        if (w == TIMER_FLASH) {
            g_tick++;
            g_flashOn = (((g_tick >> 1) & 1) == 0);
            InvalidateRect(h, NULL, FALSE);
            if (g_stopBtn)
                InvalidateRect(g_stopBtn, NULL, FALSE);
            SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (!IsWindowVisible(h))
                ShowWindow(h, SW_SHOWNOACTIVATE);
            if (g_soundFailed && (g_tick & 3) == 0 && g_cur >= 0 && g_cur < g_nal) {
                g_soundFailed = !StartSound(g_al[g_cur].tone, TRUE);
                if (!g_soundFailed)
                    Log(L"sound retry ok");
            }
            KeepMciLooping();
            if (g_soundFailed && (g_tick & 1) == 0)
                MessageBeep(MB_ICONHAND);
        }
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
        if (g_clicksLeft <= 1)
            StopAlarm(TRUE);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void SetToneText(HWND d, const wchar_t *tone)
{
    wchar_t t[MAX_PATH];
    DisplayTone(tone, t);
    SetDlgItemTextW(d, IDC_E_TONE, t);
}
static INT_PTR CALLBACK EditProc(HWND d, UINT m, WPARAM w, LPARAM l)
{
    struct EditCtx *c = (struct EditCtx *)GetWindowLongPtrW(d, DWLP_USER);
    static BOOL previewing;
    switch (m) {
    case WM_INITDIALOG:
        c = (struct EditCtx *)l;
        SetWindowLongPtrW(d, DWLP_USER, (LONG_PTR)c);
        previewing = FALSE;
        SendDlgItemMessageW(d, IDC_E_SPIN, UDM_SETBUDDY, (WPARAM)GetDlgItem(d, IDC_E_LEVEL), 0);
        SendDlgItemMessageW(d, IDC_E_SPIN, UDM_SETRANGE32, 30, c->fixed ? 100 : 99);
        SendDlgItemMessageW(d, IDC_E_SPIN, UDM_SETPOS32, 0, c->level);
        SetDlgItemInt(d, IDC_E_LEVEL, (UINT)c->level, FALSE);
        SendDlgItemMessageW(d, IDC_E_CSPIN, UDM_SETBUDDY, (WPARAM)GetDlgItem(d, IDC_E_CLICKS), 0);
        SendDlgItemMessageW(d, IDC_E_CSPIN, UDM_SETRANGE32, 2, 99);
        SendDlgItemMessageW(d, IDC_E_CSPIN, UDM_SETPOS32, 0, c->clicks);
        SetDlgItemInt(d, IDC_E_CLICKS, (UINT)c->clicks, FALSE);
        CheckDlgButton(d, IDC_E_MULTI, c->multi ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(d, IDC_E_CLICKS), c->multi);
        EnableWindow(GetDlgItem(d, IDC_E_CSPIN), c->multi);
        if (c->fixed) {
            EnableWindow(GetDlgItem(d, IDC_E_LEVEL), FALSE);
            EnableWindow(GetDlgItem(d, IDC_E_SPIN), FALSE);
            SetWindowTextW(d, L"Full charge alarm (always on)");
        } else {
            SetWindowTextW(d, c->isNew ? L"Add alarm" : L"Edit alarm");
        }
        ThemeWindow(d);
        SetToneText(d, c->tone);
        return TRUE;
    case WM_CTLCOLORDLG:
        if (g_dark)
            return (INT_PTR)g_brBg;
        break;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC:
        if (g_dark) {
            SetTextColor((HDC)w, DARK_TEXT);
            SetBkColor((HDC)w, DARK_BG);
            return (INT_PTR)g_brBg;
        }
        break;
    case WM_CTLCOLOREDIT:
        if (g_dark) {
            SetTextColor((HDC)w, DARK_TEXT);
            SetBkColor((HDC)w, DARK_EDIT);
            return (INT_PTR)g_brEdit;
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_E_MULTI: {
            BOOL on = IsDlgButtonChecked(d, IDC_E_MULTI) == BST_CHECKED;
            EnableWindow(GetDlgItem(d, IDC_E_CLICKS), on);
            EnableWindow(GetDlgItem(d, IDC_E_CSPIN), on);
            return TRUE;
        }
        case IDC_E_BROWSE: {
            OPENFILENAMEW o;
            wchar_t f[MAX_PATH];
            ZeroMemory(&o, sizeof(o));
            f[0] = 0;
            o.lStructSize = sizeof(o);
            o.hwndOwner = d;
            o.lpstrFilter = L"Audio files\0*.wav;*.mp3;*.wma;*.m4a;*.aac\0All files\0*.*\0";
            o.lpstrFile = f;
            o.nMaxFile = MAX_PATH;
            o.lpstrTitle = L"Select alarm ringtone";
            o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
            if (GetOpenFileNameW(&o)) {
                lstrcpyW(c->tone, f);
                SetToneText(d, c->tone);
            }
            return TRUE;
        }
        case IDC_E_DEFAULT:
            c->tone[0] = 0;
            SetToneText(d, c->tone);
            return TRUE;
        case IDC_E_PREVIEW:
            if (g_alarmActive) {
                MessageBeep(MB_ICONASTERISK);
            } else if (previewing) {
                StopSound();
                previewing = FALSE;
                SetDlgItemTextW(d, IDC_E_PREVIEW, L"Preview");
            } else {
                StartSound(c->tone, FALSE);
                previewing = TRUE;
                SetDlgItemTextW(d, IDC_E_PREVIEW, L"Stop");
            }
            return TRUE;
        case IDOK: {
            BOOL ok = FALSE;
            UINT v = GetDlgItemInt(d, IDC_E_LEVEL, &ok, FALSE);
            if (!c->fixed) {
                if (!ok || v < 30)
                    v = 30;
                if (v > 99)
                    v = 99;
                c->level = (int)v;
            }
            c->multi = IsDlgButtonChecked(d, IDC_E_MULTI) == BST_CHECKED;
            ok = FALSE;
            v = GetDlgItemInt(d, IDC_E_CLICKS, &ok, FALSE);
            if (!ok || v < 2)
                v = 2;
            if (v > 99)
                v = 99;
            c->clicks = (int)v;
            if (!g_alarmActive)
                StopSound();
            EndDialog(d, IDOK);
            return TRUE;
        }
        case IDCANCEL:
            if (!g_alarmActive)
                StopSound();
            EndDialog(d, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}
static void UpdateButtons(void)
{
    int sel = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
    EnableWindow(g_btnEdit, sel >= 0);
    EnableWindow(g_btnRemove, sel >= 1);
}
static void RebuildList(void)
{
    int i, pick = -1;
    wchar_t lv[32], tn[MAX_PATH], ck[32];
    LVITEM it;
    g_populating = TRUE;
    ListView_DeleteAllItems(g_list);
    for (i = 0; i < g_nal; i++) {
        if (i == 0) {
            lstrcpyW(lv, L"100%  (always on)");
        } else {
            FormatPct(g_al[i].level, lv);
        }
        ZeroMemory(&it, sizeof(it));
        it.mask = LVIF_TEXT;
        it.iItem = i;
        it.pszText = lv;
        ListView_InsertItem(g_list, &it);
        DisplayTone(g_al[i].tone, tn);
        if (g_al[i].multi && g_al[i].clicks >= 2)
            wsprintfW(ck, L"%d clicks", g_al[i].clicks);
        else
            lstrcpyW(ck, L"Off");
        ListView_SetItemText(g_list, i, 1, ck);
        ListView_SetItemText(g_list, i, 2, tn);
        ListView_SetCheckState(g_list, i, g_al[i].enabled);
        if (i >= 1 && g_al[i].level == g_selLevel && pick < 0)
            pick = i;
    }
    g_populating = FALSE;
    if (pick >= 0)
        ListView_SetItemState(g_list, pick, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    UpdateButtons();
}
static void ListChanged(void)
{
    if (g_alarmActive)
        StopAlarm(FALSE);
    SortAlarms();
    SaveSettings();
    RebuildList();
    Poll();
}
static void AddAlarm(void)
{
    struct EditCtx c;
    if (g_nal >= MAXALARMS) {
        MessageBoxW(g_main, L"You can set up to 9 extra alarms.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    ZeroMemory(&c, sizeof(c));
    c.isNew = TRUE;
    c.level = 90;
    c.multi = FALSE;
    c.clicks = 3;
    if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_ALARM), g_main, EditProc, (LPARAM)&c) == IDOK) {
        g_al[g_nal].level = c.level;
        g_al[g_nal].enabled = TRUE;
        g_al[g_nal].multi = c.multi;
        g_al[g_nal].clicks = c.clicks;
        lstrcpyW(g_al[g_nal].tone, c.tone);
        g_nal++;
        g_selLevel = c.level;
        ListChanged();
    }
}
static void EditSelected(void)
{
    struct EditCtx c;
    int i = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
    if (i < 0 || i >= g_nal)
        return;
    ZeroMemory(&c, sizeof(c));
    c.fixed = (i == 0);
    c.level = g_al[i].level;
    c.multi = g_al[i].multi;
    c.clicks = g_al[i].clicks;
    lstrcpyW(c.tone, g_al[i].tone);
    if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_ALARM), g_main, EditProc, (LPARAM)&c) == IDOK) {
        g_al[i].level = c.level;
        g_al[i].multi = c.multi;
        g_al[i].clicks = c.clicks;
        lstrcpyW(g_al[i].tone, c.tone);
        g_selLevel = c.level;
        ListChanged();
    }
}
static void RemoveSelected(void)
{
    int j, i = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
    if (i < 1 || i >= g_nal)
        return;
    for (j = i; j < g_nal - 1; j++)
        g_al[j] = g_al[j + 1];
    g_nal--;
    g_selLevel = -1;
    ListChanged();
}
static void TestSelected(void)
{
    int i = ListView_GetNextItem(g_list, -1, LVNI_SELECTED);
    if (i < 0 || i >= g_nal)
        i = 0;
    if (!g_lastAc)
        MessageBoxW(g_main, L"Plug in the charger to test the alarm.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
    else if (!g_alarmActive)
        StartAlarm(i, TRUE);
}
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE: {
        LVCOLUMN col;
        g_pct = Mk(h, L"STATIC", L"--", SS_CENTER, 20, 8, 440, 64, IDC_PCT, g_fBig);
        g_status = Mk(h, L"STATIC", L"", SS_CENTER, 20, 74, 440, 22, IDC_STATUS, g_fBase);
        g_bar = Mk(h, PROGRESS_CLASSW, NULL, 0, 30, 100, 420, 16, IDC_BAR, NULL);
        SendMessageW(g_bar, PBM_SETRANGE32, 0, 100);
        Mk(h, L"STATIC", L"Alarms (tick to turn on or off):", 0, 20, 128, 440, 20, IDC_LABEL, g_fBase);
        g_list = Mk(h, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER | WS_TABSTOP,
                    20, 150, 440, 170, IDC_LIST, g_fBase);
        ListView_SetExtendedListViewStyle(g_list, LVS_EX_FULLROWSELECT | LVS_EX_CHECKBOXES | LVS_EX_DOUBLEBUFFER);
        ZeroMemory(&col, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = (LPWSTR)L"Alarm at";
        col.cx = S(130);
        ListView_InsertColumn(g_list, 0, &col);
        col.pszText = (LPWSTR)L"Stop clicks";
        col.cx = S(90);
        ListView_InsertColumn(g_list, 1, &col);
        col.pszText = (LPWSTR)L"Ringtone";
        col.cx = S(200);
        ListView_InsertColumn(g_list, 2, &col);
        Mk(h, L"BUTTON", L"Add", WS_TABSTOP | BS_OWNERDRAW, 20, 330, 100, 32, IDC_ADD, g_fBase);
        g_btnEdit = Mk(h, L"BUTTON", L"Edit", WS_TABSTOP | BS_OWNERDRAW, 130, 330, 100, 32, IDC_EDIT, g_fBase);
        g_btnRemove = Mk(h, L"BUTTON", L"Remove", WS_TABSTOP | BS_OWNERDRAW, 240, 330, 100, 32, IDC_REMOVE, g_fBase);
        Mk(h, L"BUTTON", L"Test Alarm", WS_TABSTOP | BS_OWNERDRAW, 350, 330, 110, 32, IDC_TEST, g_fBase);
        g_awake = Mk(h, L"BUTTON", L"Keep PC awake while charging (so alarms are not missed)",
                     WS_TABSTOP | BS_AUTOCHECKBOX, 20, 374, 440, 24, IDC_AWAKE, g_fBase);
        SendMessageW(g_awake, BM_SETCHECK, g_keepAwake ? BST_CHECKED : BST_UNCHECKED, 0);
        Mk(h, L"BUTTON", L"Hide to Tray", WS_TABSTOP | BS_OWNERDRAW, 140, 406, 200, 32, IDC_HIDE, g_fBase);
        Mk(h, L"STATIC", L"Stop Alarm silences it until you unplug the charger.", SS_CENTER, 20, 450, 440, 20, IDC_NOTE, g_fBase);
        ThemeWindow(h);
        RebuildList();
        return 0;
    }
    case WM_ERASEBKGND:
        if (g_dark) {
            RECT r;
            GetClientRect(h, &r);
            FillRect((HDC)w, &r, g_brBg);
            return 1;
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        if (g_dark) {
            SetTextColor((HDC)w, DARK_TEXT);
            SetBkColor((HDC)w, DARK_BG);
            return (LRESULT)g_brBg;
        }
        break;
    case WM_SETTINGCHANGE:
        if (l && lstrcmpW((LPCWSTR)l, L"ImmersiveColorSet") == 0) {
            RefreshDarkState();
            ThemeWindow(h);
        }
        break;
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT d = (LPDRAWITEMSTRUCT)l;
        if (d->CtlType == ODT_BUTTON) {
            wchar_t t[64];
            BOOL dis = (d->itemState & ODS_DISABLED) != 0;
            BOOL pr = (d->itemState & ODS_SELECTED) != 0;
            COLORREF c1, c2, ed, fg;
            HBRUSH bgb = CreateSolidBrush(g_dark ? DARK_BG : (COLORREF)GetSysColor(COLOR_BTNFACE));
            FillRect(d->hDC, &d->rcItem, bgb);
            DeleteObject(bgb);
            t[0] = 0;
            GetWindowTextW(d->hwndItem, t, 64);
            if (g_dark) {
                if (dis) {
                    c1 = RGB(58, 58, 58);
                    c2 = RGB(50, 50, 50);
                    ed = RGB(40, 40, 40);
                    fg = RGB(125, 125, 125);
                } else {
                    c1 = RGB(100, 100, 100);
                    c2 = RGB(52, 52, 52);
                    ed = RGB(16, 16, 16);
                    fg = RGB(248, 248, 248);
                }
            } else if (dis) {
                c1 = RGB(240, 240, 240);
                c2 = RGB(230, 230, 230);
                ed = RGB(200, 200, 200);
                fg = RGB(150, 150, 150);
            } else {
                c1 = RGB(255, 255, 255);
                c2 = RGB(212, 212, 212);
                ed = RGB(120, 120, 120);
                fg = RGB(0, 0, 0);
            }
            Draw3DButton(d->hDC, d->rcItem, t, g_fBase, c1, c2, ed, fg, pr, dis, (d->itemState & ODS_FOCUS) != 0, S(9));
            return TRUE;
        }
        break;
    }
    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)l;
        if (nh->hwndFrom == g_list) {
            if (nh->code == LVN_ITEMCHANGED && !g_populating) {
                LPNMLISTVIEW lv = (LPNMLISTVIEW)l;
                if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK)) {
                    BOOL on = (((lv->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2);
                    if (lv->iItem == 0 && !on) {
                        g_populating = TRUE;
                        ListView_SetCheckState(g_list, 0, TRUE);
                        g_populating = FALSE;
                    } else if (lv->iItem > 0 && lv->iItem < g_nal) {
                        g_al[lv->iItem].enabled = on;
                        SaveSettings();
                        Poll();
                    }
                }
                if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED))
                    UpdateButtons();
            } else if (nh->code == NM_DBLCLK) {
                EditSelected();
            }
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_AWAKE:
            g_keepAwake = (SendMessageW(g_awake, BM_GETCHECK, 0, 0) == BST_CHECKED);
            SaveSettings();
            UpdateExecState();
            break;
        case IDC_ADD:
            AddAlarm();
            break;
        case IDC_EDIT:
            EditSelected();
            break;
        case IDC_REMOVE:
            RemoveSelected();
            break;
        case IDC_TEST:
            TestSelected();
            break;
        case IDC_HIDE:
            HideToTray();
            break;
        case ID_TRAY_OPEN:
            ShowMain();
            break;
        case ID_TRAY_EXIT:
            g_quitting = TRUE;
            DestroyWindow(h);
            break;
        }
        return 0;
    case WM_TRAY:
        if (LOWORD(l) == WM_LBUTTONUP || LOWORD(l) == WM_LBUTTONDBLCLK) {
            ShowMain();
        } else if (LOWORD(l) == WM_RBUTTONUP) {
            POINT pt;
            HMENU menu = CreatePopupMenu();
            GetCursorPos(&pt);
            AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"Open");
            AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit");
            SetMenuDefaultItem(menu, ID_TRAY_OPEN, FALSE);
            SetForegroundWindow(h);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, NULL);
            PostMessageW(h, WM_NULL, 0, 0);
            DestroyMenu(menu);
        }
        return 0;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED)
            HideToTray();
        return 0;
    case WM_TIMER:
        if (w == TIMER_POLL)
            Poll();
        return 0;
    case WM_POWERBROADCAST:
        if (w == 0x8013 && l) {
            POWERBROADCAST_SETTING *pb = (POWERBROADCAST_SETTING *)l;
            if (pb->DataLength >= 4) {
                DWORD v = *(DWORD *)pb->Data;
                if (!memcmp(&pb->PowerSetting, &GUID_PCT, sizeof(GUID))) {
                    if (v <= 100)
                        g_nfPct = (int)v;
                } else if (!memcmp(&pb->PowerSetting, &GUID_ACDC, sizeof(GUID))) {
                    g_nfAc = (int)v;
                }
                Poll();
            }
        } else if (w == PBT_APMPOWERSTATUSCHANGE || w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND || w == PBT_APMSUSPEND) {
            wchar_t lb[80];
            wsprintfW(lb, L"power event 0x%X", (unsigned)w);
            Log(lb);
            if (w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) {
                Shell_NotifyIconW(NIM_ADD, &g_nid);
                SetTimer(g_main, TIMER_POLL, 1000, NULL);
            }
            Poll();
        }
        return TRUE;
    case WM_SHOWMAIN:
        ShowMain();
        return 0;
    case WM_QUITAPP:
        g_quitting = TRUE;
        DestroyWindow(h);
        return 0;
    case WM_CLOSE:
        if (g_quitting)
            DestroyWindow(h);
        else
            HideToTray();
        return 0;
    case WM_QUERYENDSESSION:
        Log(L"WM_QUERYENDSESSION");
        return TRUE;
    case WM_ENDSESSION:
        Log(w ? L"WM_ENDSESSION ending" : L"WM_ENDSESSION cancelled");
        if (w) {
            StopSound();
            Shell_NotifyIconW(NIM_DELETE, &g_nid);
        }
        return 0;
    case WM_DESTROY:
        Log(L"WM_DESTROY (app exiting)");
        if (g_pnPct)
            UnregisterPowerSettingNotification(g_pnPct);
        if (g_pnAc)
            UnregisterPowerSettingNotification(g_pnAc);
        KillTimer(h, TIMER_POLL);
        StopSound();
        SetThreadExecutionState(ES_CONTINUOUS);
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        if (g_alarm)
            DestroyWindow(g_alarm);
        PostQuitMessage(0);
        return 0;
    default:
        if (m == g_msgTaskbar && g_msgTaskbar) {
            Shell_NotifyIconW(NIM_ADD, &g_nid);
            return 0;
        }
        break;
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    HANDLE mutex;
    WNDCLASSEXW wc;
    INITCOMMONCONTROLSEX icc;
    NONCLIENTMETRICSW ncm;
    HDC sdc;
    RECT wa, rc;
    DWORD style;
    int w, hgt, x, y, argc, ai, tries;
    LPWSTR *argv;
    BOOL bg = FALSE;
    MSG msg;
    (void)prev;
    (void)cmd;
    (void)show;
    g_inst = inst;
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (ai = 1; ai < argc; ai++)
            if (lstrcmpiW(argv[ai], L"/background") == 0)
                bg = TRUE;
        LocalFree(argv);
    }
    mutex = CreateMutexW(NULL, FALSE, L"BatteryFullAlarm_SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!bg) {
            for (tries = 0; tries < 15; tries++) {
                HWND existing = FindWindowW(CLS_MAIN, NULL);
                if (existing) {
                    PostMessageW(existing, WM_SHOWMAIN, 0, 0);
                    break;
                }
                Sleep(200);
            }
        }
        return 0;
    }
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS;
    InitCommonControlsEx(&icc);
    RefreshDarkState();
    sdc = GetDC(NULL);
    g_dpi = GetDeviceCaps(sdc, LOGPIXELSX);
    ReleaseDC(NULL, sdc);
    if (g_dpi < 96)
        g_dpi = 96;
    g_fBase = MakeFont(9, FW_NORMAL);
    g_fBold = MakeFont(11, FW_BOLD);
    g_fBig = MakeFont(36, FW_BOLD);
    g_fTitle = MakeFont(28, FW_BOLD);
    g_fText = MakeFont(16, FW_SEMIBOLD);
    g_fStop = MakeFont(26, FW_BOLD);
    g_fHead = MakeFont(10, FW_BOLD);
    g_fHint = MakeFont(17, FW_BOLD);
    if (!g_fBase) {
        ZeroMemory(&ncm, sizeof(ncm));
        ncm.cbSize = sizeof(ncm);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
        g_fBase = CreateFontIndirectW(&ncm.lfMessageFont);
    }
    BuildAlarmWav();
    LoadSettings();
    SortAlarms();
    g_msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = CLS_MAIN;
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = AlarmProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = CLS_ALARM;
    RegisterClassExW(&wc);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    w = S(POP_W);
    hgt = S(POP_H);
    x = wa.left + ((wa.right - wa.left) - w) / 2;
    y = wa.top + ((wa.bottom - wa.top) - hgt) / 2;
    g_alarm = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, CLS_ALARM, APP_TITLE,
                              WS_POPUP | WS_CLIPCHILDREN, x, y, w, hgt, NULL, NULL, inst, NULL);
    style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    rc.left = 0;
    rc.top = 0;
    rc.right = S(480);
    rc.bottom = S(480);
    AdjustWindowRect(&rc, style, FALSE);
    w = rc.right - rc.left;
    hgt = rc.bottom - rc.top;
    x = wa.left + ((wa.right - wa.left) - w) / 2;
    y = wa.top + ((wa.bottom - wa.top) - hgt) / 2;
    if (y < wa.top)
        y = wa.top;
    g_main = CreateWindowExW(0, CLS_MAIN, APP_TITLE, style, x, y, w, hgt, NULL, NULL, inst, NULL);
    if (!g_main)
        return 1;
    LogTrim();
    {
        wchar_t exe[MAX_PATH], cmd[MAX_PATH + 32];
        HKEY k;
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        wsprintfW(cmd, L"\"%s\" /background", exe);
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
            RegSetValueExW(k, L"BatteryFullAlarm", 0, REG_SZ, (const BYTE *)cmd, (lstrlenW(cmd) + 1) * sizeof(wchar_t));
            RegCloseKey(k);
        }
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run", 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            RegDeleteValueW(k, L"BatteryFullAlarm");
            RegCloseKey(k);
        }
    }
    {
        wchar_t lb[120];
        g_pnPct = RegisterPowerSettingNotification(g_main, &GUID_PCT, DEVICE_NOTIFY_WINDOW_HANDLE);
        g_pnAc = RegisterPowerSettingNotification(g_main, &GUID_ACDC, DEVICE_NOTIFY_WINDOW_HANDLE);
        wsprintfW(lb, L"start v1.5.0 background=%d notify=%d/%d", (int)bg, g_pnPct != NULL, g_pnAc != NULL);
        Log(lb);
    }
#ifdef TEST_NF
    g_nfPct = TEST_NF;
    g_nfAc = 0;
#endif
    AddTray(g_main);
    SetTimer(g_main, TIMER_POLL, 1000, NULL);
    if (bg) {
        g_balloonShown = TRUE;
    } else {
        ShowWindow(g_main, SW_SHOW);
        UpdateWindow(g_main);
    }
    Poll();
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_main, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return (int)msg.wParam;
}
