/* Universal Extractor 2 - C/WinAPI port: Win32 GUI */
#include "app.h"

/* control IDs */
#define IDC_MAIN_FILE_EDIT   1001
#define IDC_MAIN_FILE_BROWSE 1002
#define IDC_MAIN_DIR_EDIT    1003
#define IDC_MAIN_DIR_BROWSE  1004
#define IDC_MAIN_LOCK        1005
#define IDC_MAIN_EXTRACT     1006
#define IDC_MAIN_SCAN        1007
#define IDC_MAIN_OK          1011
#define IDC_MAIN_BATCH       1012
#define IDC_MAIN_CANCEL      1013
#define IDC_MAIN_FILE_LABEL  1014
#define IDC_MAIN_DIR_LABEL   1015

/* menu command IDs */
#define CMD_FILE_OPEN        4101
#define CMD_FILE_KEEPOPEN    4102
#define CMD_FILE_TOPMOST     4103
#define CMD_FILE_SHOWBATCH   4104
#define CMD_FILE_CLEARBATCH  4105
#define CMD_FILE_OPENLOG     4106
#define CMD_FILE_OPENLOGDIR  4107
#define CMD_FILE_DELLOGS     4108
#define CMD_FILE_QUIT        4109
#define CMD_EDIT_SILENT      4201
#define CMD_EDIT_PASSWORDS   4202
#define CMD_EDIT_CONTEXT     4203
#define CMD_EDIT_PREFS       4204
#define CMD_HELP_UPDATE      4301
#define CMD_HELP_FEEDBACK    4302
#define CMD_HELP_PLUGINS     4303
#define CMD_HELP_FIRSTSTART  4304
#define CMD_HELP_WEB1        4305
#define CMD_HELP_WEB2        4306
#define CMD_HELP_GITHUB      4307
#define CMD_HELP_STATS       4308
#define CMD_HELP_PROGDIR     4309
#define CMD_HELP_CONFIG      4310
#define CMD_HELP_ABOUT       4311

#define WM_TRAYICON (WM_APP + 1)
#define TRAY_UID 1

static HWND g_hMain = NULL;
static HWND g_hTrayBox = NULL;
static HWND g_hTrayFile = NULL;
static HWND g_hTrayStatus = NULL;
static HWND g_hTrayExt = NULL;
static HFONT g_hFont = NULL;
static HFONT g_hBoldFont = NULL;
static HFONT g_hMonoFont = NULL;
static HFONT g_hTitleFont = NULL;
static HBRUSH g_hDarkBrush = NULL;
static HBRUSH g_hWhiteBrush = NULL;
static int g_lightBg = 0;
static int g_themeInited = 0;
static NOTIFYICONDATAW g_nid;
static int g_trayCreated = 0;

/* DPI metrics (manifest declares PerMonitorV2 awareness) */
static int g_dpi = 96;
static double g_scale = 1.0;
static int g_dpiInited = 0;

typedef UINT (WINAPI *GetDpiForSystemFn)(void);
typedef BOOL (WINAPI *GetDpiForWindowFn)(HWND);
typedef BOOL (WINAPI *AdjustWindowRectExForDpiFn)(LPRECT, DWORD, BOOL, DWORD, UINT);

typedef struct { int cx; int cy; } DpiVec;

static void ensureGuiMetrics(void) {
    if (g_dpiInited) return;
    g_dpiInited = 1;
    HDC hdc = GetDC(NULL);
    int dpi = 0;
    if (hdc) { dpi = GetDeviceCaps(hdc, LOGPIXELSX); ReleaseDC(NULL, hdc); }
    if (dpi < 96) dpi = 96;
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        GetDpiForSystemFn fn = (GetDpiForSystemFn)(void *)GetProcAddress(user32, "GetDpiForSystem");
        if (fn) {
            UINT sdpi = fn();
            if (sdpi >= 96) dpi = (int)sdpi;
        }
    }
    g_dpi = dpi;
    g_scale = (double)dpi / 96.0;
}

static int S(int v) { return (int)((double)v * g_scale + 0.5); }

static void ensureTheme(void) {
    if (g_themeInited) return;
    g_themeInited = 1;
    int light = 1;
    if (isWin10OrNewer()) {
        DWORD v = 1;
        if (regReadDword(HKEY_CURRENT_USER,
                         L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                         L"AppsUseLightTheme", &v))
            light = v != 0;
    } else {
        light = 0;
    }
    HIGHCONTRASTW hc;
    memset(&hc, 0, sizeof(hc));
    hc.cbSize = sizeof(hc);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
        (hc.dwFlags & HCF_HIGHCONTRASTON))
        light = 0;
    g_lightBg = light;
    if (!g_hWhiteBrush) g_hWhiteBrush = CreateSolidBrush(RGB(255, 255, 255));
}

static HBRUSH windowBgBrush(void) {
    ensureTheme();
    if (g_lightBg && g_hWhiteBrush) return g_hWhiteBrush;
    return (HBRUSH)(COLOR_BTNFACE + 1);
}

static LRESULT handleStaticColor(HWND hw, WPARAM wp) {
    (void)hw;
    ensureTheme();
    if (g_lightBg && g_hWhiteBrush) {
        HDC hdc = (HDC)wp;
        SetBkColor(hdc, RGB(255, 255, 255));
        SetTextColor(hdc, RGB(0, 0, 0));
        return (LRESULT)g_hWhiteBrush;
    }
    return (LRESULT)(HBRUSH)(COLOR_BTNFACE + 1);
}

static void destroyGuiFonts(void) {
    if (g_hFont) { DeleteObject(g_hFont); g_hFont = NULL; }
    if (g_hBoldFont) { DeleteObject(g_hBoldFont); g_hBoldFont = NULL; }
    if (g_hMonoFont) { DeleteObject(g_hMonoFont); g_hMonoFont = NULL; }
    if (g_hTitleFont) { DeleteObject(g_hTitleFont); g_hTitleFont = NULL; }
}

static void ensureGuiFonts(void) {
    ensureGuiMetrics();
    ensureTheme();
    if (g_hFont) return;
    int h9 = -MulDiv(9, g_dpi, 72);
    int h12 = -MulDiv(12, g_dpi, 72);
    /* AutoIt's default GUI font is the system shell font: SimSun on CJK
       Windows, MS Shell Dlg elsewhere. Match that so the main window looks
       like the original AutoIt build. */
    const WCHAR *face = L"MS Shell Dlg";
    LANGID langId = GetSystemDefaultUILanguage();
    if (PRIMARYLANGID(langId) == LANG_CHINESE) face = L"SimSun";
    g_hFont = CreateFontW(h9, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    g_hBoldFont = CreateFontW(h9, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Arial");
    g_hMonoFont = CreateFontW(h9, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_hTitleFont = CreateFontW(h12, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

/* ---------------- helpers ---------------- */
static int measureTextPhys(const WCHAR *text, HFONT font) {
    if (!text) return 0;
    HDC dc = GetDC(NULL);
    if (!dc) return 0;
    HGDIOBJ old = SelectObject(dc, font ? font : g_hFont);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return sz.cx;
}

static HWND mkCtrl(const WCHAR *cls, const WCHAR *text, DWORD style, int x, int y, int w, int h, HWND parent, int id) {
    ensureGuiFonts();
    HWND hw = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), parent,
                              (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (hw && g_hFont) SendMessageW(hw, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    return hw;
}

static void centerWindow(HWND hw, HWND owner) {
    RECT rc, orc;
    GetWindowRect(hw, &rc);
    if (owner && IsWindow(owner)) GetWindowRect(owner, &orc);
    else { orc.left = 0; orc.top = 0; orc.right = GetSystemMetrics(SM_CXSCREEN); orc.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int x = orc.left + ((orc.right - orc.left) - w) / 2;
    int y = orc.top + ((orc.bottom - orc.top) - h) / 2;
    SetWindowPos(hw, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

void guiMessage(UINT flags, const WCHAR *title, const WCHAR *text) {
    MessageBoxW(g_hMain && IsWindow(g_hMain) ? g_hMain : NULL, text ? text : L"", title ? title : APP_TITLE, flags);
}

/* ---------------- tray status box ---------------- */
static LRESULT CALLBACK trayBoxProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, RGB(255, 255, 255));
        SetBkColor(hdc, RGB(45, 45, 45));
        return (LRESULT)g_hDarkBrush;
    }
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hw, &rc);
        FillRect((HDC)wp, &rc, g_hDarkBrush);
        return 1;
    }
    case WM_DESTROY:
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

static void ensureTrayBoxClass(void) {
    static int registered = 0;
    if (registered) return;
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = trayBoxProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"UniExtractTrayBox";
    RegisterClassW(&wc);
    registered = 1;
}

void showTrayMessageBox(const WCHAR *message) {
    deleteTrayMessageBox();
    if (g_app.bOptNoStatusBox) return;

    /* hide when a fullscreen app is active */
    if (g_app.bOptHideStatusBoxIfFullscreen) {
        HWND fg = GetForegroundWindow();
        RECT rc;
        if (fg && GetWindowRect(fg, &rc)) {
            if (rc.left <= 0 && rc.top <= 0 && rc.right >= GetSystemMetrics(SM_CXSCREEN) &&
                rc.bottom >= GetSystemMetrics(SM_CYSCREEN)) return;
        }
    }
    ensureTrayBoxClass();
    ensureGuiFonts();
    if (!g_hDarkBrush) g_hDarkBrush = CreateSolidBrush(RGB(45, 45, 45));

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = S(225), h = S(100);
    int x = wa.right - w - S(15), y = wa.bottom - h - S(15);

    g_hTrayBox = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"UniExtractTrayBox", APP_NAME,
                                 WS_POPUP, x, y, w, h, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_hTrayBox) return;
    WCHAR fname[128];
    if (g_app.filename[0]) {
        _snwprintf(fname, COUNT_OF(fname), L"%s.%s", getFileName(), g_app.fileext);
        if (wcslen(fname) > 28) { fname[28] = 0; strCat(fname, COUNT_OF(fname), L" [...]"); }
    } else fname[0] = 0;
    WCHAR msg[256];
    strCopy(msg, COUNT_OF(msg), message ? message : L"");
    if (wcslen(msg) > 56) { msg[56] = 0; strCat(msg, COUNT_OF(msg), L" [...]"); }

    g_hTrayFile = CreateWindowExW(0, L"STATIC", fname, WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP, S(15), S(12), S(200), S(16),
                                  g_hTrayBox, NULL, GetModuleHandleW(NULL), NULL);
    g_hTrayStatus = CreateWindowExW(0, L"STATIC", msg, WS_CHILD | WS_VISIBLE, S(15), S(34), S(200), S(30),
                                    g_hTrayBox, NULL, GetModuleHandleW(NULL), NULL);
    g_hTrayExt = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER, S(15), S(70), S(200), S(20),
                                 g_hTrayBox, NULL, GetModuleHandleW(NULL), NULL);
    if (g_hBoldFont) {
        SendMessageW(g_hTrayFile, WM_SETFONT, (WPARAM)g_hBoldFont, TRUE);
        SendMessageW(g_hTrayStatus, WM_SETFONT, (WPARAM)g_hBoldFont, TRUE);
        SendMessageW(g_hTrayExt, WM_SETFONT, (WPARAM)g_hBoldFont, TRUE);
    }
    ShowWindow(g_hTrayBox, SW_SHOWNOACTIVATE);
}

void setTrayMessageBoxText(const WCHAR *text) {
    if (!g_hTrayBox) return;
    if (g_hTrayExt) SetWindowTextW(g_hTrayExt, text ? text : L"");
}

void deleteTrayMessageBox(void) {
    if (!g_hTrayBox) return;
    DestroyWindow(g_hTrayBox);
    g_hTrayBox = NULL;
    g_hTrayFile = g_hTrayStatus = g_hTrayExt = NULL;
}

static void copyEditSelection(HWND edit, HWND owner) {
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return;
    WCHAR *full = (WCHAR *)malloc((size_t)(len + 2) * sizeof(WCHAR));
    if (!full) return;
    GetWindowTextW(edit, full, len + 1);
    DWORD s = 0, e = 0;
    SendMessageW(edit, EM_GETSEL, (WPARAM)&s, (LPARAM)&e);
    if (e <= s) { s = 0; e = (DWORD)len; }
    if (e > (DWORD)len) e = (DWORD)len;
    WCHAR *sel = full + s;
    sel[e - s] = 0;
    if (OpenClipboard(owner)) {
        EmptyClipboard();
        size_t bytes = (wcslen(sel) + 1) * sizeof(WCHAR);
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hg) {
            memcpy(GlobalLock(hg), sel, bytes);
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        }
        CloseClipboard();
    }
    free(full);
}

/* ---------------- generic modal dialog helper ---------------- */
typedef struct {
    HWND hwnd;
    int done;
    int result;
} DialogCtx;

static void modalLoop(HWND hw, HWND owner) {
    EnableWindow(owner, FALSE);
    ShowWindow(hw, SW_SHOW);
    UpdateWindow(hw);
    MSG msg;
    while (IsWindow(hw) && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { DestroyWindow(hw); break; }
        if (!IsDialogMessageW(hw, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (IsWindow(hw)) DestroyWindow(hw);
    EnableWindow(owner, TRUE);
    if (owner) SetForegroundWindow(owner);
}

/* ---------------- simple message dialogs ---------------- */
static INT_PTR CALLBACK fileScanDlgProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    static WCHAR *text = NULL;
    switch (msg) {
    case WM_INITDIALOG: {
        text = (WCHAR *)lp;
        SetDlgItemTextW(hw, 100, text);
        SetDlgItemTextW(hw, 101, langGet(L"FILESCAN_TITLE"));
        SetDlgItemTextW(hw, IDOK, langGet(L"OK_BUT"));
        SetDlgItemTextW(hw, 102, langGet(L"COPY_BUT"));
        if (g_hMonoFont) SendDlgItemMessageW(hw, 100, WM_SETFONT, (WPARAM)g_hMonoFont, TRUE);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) { EndDialog(hw, 1); return TRUE; }
        if (LOWORD(wp) == 102) {
            copyEditSelection(GetDlgItem(hw, 100), hw);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(hw, 1);
        return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK errorDlgProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    const WCHAR **params = (const WCHAR **)lp;
    switch (msg) {
    case WM_INITDIALOG: {
        SetDlgItemTextW(hw, 100, params[0]);
        SetDlgItemTextW(hw, 101, params[1]);
        SetDlgItemTextW(hw, 102, params[2]);
        SetDlgItemTextW(hw, IDOK, langGet(L"OK_BUT"));
        SetDlgItemTextW(hw, 103, langGet(L"FEEDBACK_TITLE_LABEL"));
        if (params[3] && params[3][0]) {
            SetDlgItemTextW(hw, 104, params[3]);
            if (g_hMonoFont) SendDlgItemMessageW(hw, 104, WM_SETFONT, (WPARAM)g_hMonoFont, TRUE);
            ShowWindow(GetDlgItem(hw, 104), SW_SHOW);
            ShowWindow(GetDlgItem(hw, 105), SW_SHOW);
        }
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) { EndDialog(hw, 1); return TRUE; }
        if (LOWORD(wp) == 103) {
            ShellExecuteW(NULL, L"open", URL_GITHUB L"/issues/new/choose", NULL, NULL, SW_SHOW);
            EndDialog(hw, 1);
            return TRUE;
        }
        if (LOWORD(wp) == 105) {
            copyEditSelection(GetDlgItem(hw, 104), hw);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(hw, 1);
        return TRUE;
    }
    return FALSE;
}

/* Simple dialog built dynamically (avoids resource templates) */
typedef struct {
    const WCHAR *title;
    const WCHAR *text;
    const WCHAR *editText;
    int hasEdit;
    int width, height;
    int showFeedback;
    int result;
} SimpleDlg;

static LRESULT CALLBACK simpleDlgProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    SimpleDlg *d = (SimpleDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORSTATIC: return handleStaticColor(hw, wp);
    case WM_NCCREATE: {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
        SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    case WM_CREATE: {
        d = (SimpleDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        int y = 16;
        HWND lbl = mkCtrl(L"STATIC", d->text, SS_LEFT, 16, y, d->width - 32, d->hasEdit ? 48 : 90, hw, 0);
        (void)lbl;
        y += d->hasEdit ? 52 : 94;
        if (d->hasEdit) {
            HWND edit = mkCtrl(L"EDIT", d->editText ? d->editText : L"", WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
                               16, y, d->width - 32, 120, hw, 100);
            if (g_hMonoFont) SendMessageW(edit, WM_SETFONT, (WPARAM)g_hMonoFont, TRUE);
            mkCtrl(L"BUTTON", langGet(L"COPY_BUT"), BS_PUSHBUTTON, d->width - 110, y + 128, 90, 26, hw, 101);
            y += 160;
        } else {
            y = d->height - 48;
        }
        if (d->showFeedback)
            mkCtrl(L"BUTTON", langGet(L"FEEDBACK_TITLE_LABEL"), BS_PUSHBUTTON, 16, d->height - 48, 110, 28, hw, 103);
        mkCtrl(L"BUTTON", langGet(L"OK_BUT"), BS_DEFPUSHBUTTON, d->width - 110, d->height - 48, 90, 28, hw, IDOK);
        return 0;
    }
    case WM_COMMAND:
        d = (SimpleDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) { DestroyWindow(hw); return 0; }
        if (LOWORD(wp) == 103) {
            ShellExecuteW(NULL, L"open", URL_GITHUB L"/issues/new/choose", NULL, NULL, SW_SHOW);
            DestroyWindow(hw);
            return 0;
        }
        if (LOWORD(wp) == 101) {
            copyEditSelection(GetDlgItem(hw, 100), hw);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hw);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

static void showSimpleDlg(const WCHAR *title, const WCHAR *text, const WCHAR *editText, int hasEdit, int showFeedback) {
    static int reg = 0;
    if (!reg) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = simpleDlgProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = windowBgBrush();
        wc.lpszClassName = L"UniExtractSimpleDlg";
        RegisterClassW(&wc);
        reg = 1;
    }
    SimpleDlg d;
    memset(&d, 0, sizeof(d));
    d.title = title;
    d.text = text;
    d.editText = editText;
    d.hasEdit = hasEdit;
    d.showFeedback = showFeedback;
    d.width = 460;
    d.height = hasEdit ? (showFeedback ? 320 : 300) : (showFeedback ? 210 : 170);
    ensureGuiFonts();
    HWND hw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"UniExtractSimpleDlg", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, S(d.width), S(d.height), g_hMain, NULL, GetModuleHandleW(NULL), &d);
    centerWindow(hw, g_hMain);
    modalLoop(hw, g_hMain);
}

void guiShowFileScan(void) {
    if (g_app.silentmode) return;
    StrBuf sb;
    sbInit(&sb);
    filetypeGet(1, 48, &sb);
    showSimpleDlg(APP_NAME, langGet(L"FILESCAN_TITLE"), sbStr(&sb), 1, 0);
    sbFree(&sb);
}

void guiShowUnknownExt(void) {
    if (g_app.silentmode) return;
    StrBuf sb;
    sbInit(&sb);
    filetypeGet(1, 50, &sb);
    const WCHAR *msg = langGet1(L"UNKNOWN_FILETYPE", g_app.filenamefull);
    WCHAR title[256];
    _snwprintf(title, COUNT_OF(title), L"%s", langGet(L"UNKNOWN_FILETYPE_TITLE"));
    showSimpleDlg(title, msg, sb.len ? sbStr(&sb) : NULL, sb.len ? 1 : 0, 1);
    sbFree(&sb);
}

void guiShowErrorWithFeedback(const WCHAR *titleKey, const WCHAR *text) {
    if (g_app.silentmode) return;
    showSimpleDlg(langGet(titleKey), text, NULL, 0, 1);
}

void guiShowCommandLineHelp(void) {
    if (g_app.silentmode) return;
    StrBuf sb;
    sbInit(&sb);
    sbAppendFmt(&sb, L"%s\r\n\r\n", langGet1(L"HELP_TITLE", APP_NAME));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_USAGE_TITLE"));
    sbAppendFmt(&sb, L"  %s\r\n\r\n", langGet1(L"HELP_USAGE", APP_NAME));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_ARGUMENTS"));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_FILENAME"));
    sbAppendFmt(&sb, L"%s\r\n", langGet1(L"HELP_SCAN", L"/scan"));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_DESTINATION"));
    sbAppendFmt(&sb, L"%s\r\n", langGet1(L"HELP_SILENT", L"/silent"));
    sbAppendFmt(&sb, L"%s\r\n", langGet1(L"HELP_BATCH", L"/batch"));
    sbAppendFmt(&sb, L"%s\r\n", langGet1(L"HELP_TYPE", L"/type"));
    sbAppendFmt(&sb, L"%s%s\r\n", langGet1(L"HELP_SUB", L"/sub"), langGet1(L"HELP_LAST", L"/last"));
    sbAppendFmt(&sb, L"%s\r\n", langGet1(L"HELP_NOARGS", APP_NAME));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_EXAMPLE_TITLE"));
    sbAppendFmt(&sb, L"  %s\r\n", langGet1(L"HELP_EXAMPLE", APP_NAME));
    sbAppendFmt(&sb, L"%s\r\n", langGet(L"HELP_MORE"));
    showSimpleDlg(APP_NAME L" - " L"Command Line Help", sbStr(&sb), NULL, 0, 0);
    sbFree(&sb);
}

void guiShowAbout(void) {
    WCHAR text[1024];
    _snwprintf(text, COUNT_OF(text),
               L"%s %s (%s)\r\n\r\n"
               L"Author: Jared Breland, Bioruebe, dodo (fork)\r\n"
               L"Homepage: %s\r\n"
               L"License: GNU General Public License v2\r\n\r\n"
               L"C/WinAPI port of the original AutoIt version.",
               APP_NAME, APP_VERSION, APP_CODENAME, URL_WEBSITE);
    guiMessage(MB_ICONINFORMATION, APP_TITLE, text);
}

/* ---------------- method selection dialogs ---------------- */
typedef struct {
    const WCHAR *title;
    const WCHAR *header;
    const WCHAR *text;
    const WCHAR *const *options;
    int count;
    int listMode;
    const WCHAR *standard;
    HWND list;
    int resultIndex;
    WCHAR resultText[512];
    int hasResultText;
    int width;
    int height;
} MethodDlg;

static LRESULT CALLBACK methodDlgProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    MethodDlg *d = (MethodDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORSTATIC: return handleStaticColor(hw, wp);
    case WM_NCCREATE:
        SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        return TRUE;
    case WM_CREATE: {
        d = (MethodDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        int w = d->width, h = d->height;
        if (d->listMode) {
            mkCtrl(L"STATIC", d->text, SS_CENTER | SS_NOPREFIX, 10, 8, w - 20, 130, hw, 0);
            d->list = mkCtrl(L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 24, 144, w - 48, h - 190, hw, 100);
            if (d->standard) SendMessageW(d->list, LB_ADDSTRING, 0, (LPARAM)d->standard);
            for (int i = 0; i < d->count; ++i) SendMessageW(d->list, LB_ADDSTRING, 0, (LPARAM)d->options[i]);
            SendMessageW(d->list, LB_SETCURSEL, 0, 0);
            mkCtrl(L"BUTTON", langGet(L"OK_BUT"), BS_DEFPUSHBUTTON, 40, h - 38, 81, 26, hw, IDOK);
            mkCtrl(L"BUTTON", langGet(L"CANCEL_BUT"), BS_PUSHBUTTON, w - 120, h - 38, 81, 26, hw, IDCANCEL);
        } else {
            mkCtrl(L"STATIC", d->header, SS_LEFT, 8, 8, w - 16, 22, hw, 0);
            mkCtrl(L"STATIC", d->text, SS_LEFT, 8, 30, w - 16, 62, hw, 0);
            int y = 96;
            for (int i = 0; i < d->count; ++i) {
                HWND rb = mkCtrl(L"BUTTON", d->options[i], BS_AUTORADIOBUTTON | WS_GROUP, 12, y, w - 100, 22, hw, 200 + i);
                if (i == 0) SendMessageW(rb, BM_SETCHECK, BST_CHECKED, 0);
                y += 24;
            }
            mkCtrl(L"BUTTON", langGet(L"OK_BUT"), BS_DEFPUSHBUTTON, w - 90, 96 + d->count * 12, 80, 24, hw, IDOK);
            mkCtrl(L"BUTTON", langGet(L"CANCEL_BUT"), BS_PUSHBUTTON, w - 90, 96 + d->count * 12 + 30, 80, 24, hw, IDCANCEL);
        }
        return 0;
    }
    case WM_COMMAND:
        d = (MethodDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (LOWORD(wp) == IDOK) {
            if (d->listMode) {
                int sel = (int)SendMessageW(d->list, LB_GETCURSEL, 0, 0);
                if (sel == LB_ERR) sel = 0;
                if (d->standard && sel == 0) {
                    d->resultIndex = 0;
                } else {
                    int idx = d->standard ? sel - 1 : sel;
                    if (idx >= 0 && idx < d->count) {
                        d->resultIndex = idx + 1;
                        strCopy(d->resultText, COUNT_OF(d->resultText), d->options[idx]);
                        d->hasResultText = 1;
                    }
                }
            } else {
                for (int i = 0; i < d->count; ++i) {
                    if (IsDlgButtonChecked(hw, 200 + i) == BST_CHECKED) { d->resultIndex = i + 1; break; }
                }
            }
            DestroyWindow(hw);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { d->resultIndex = -1; DestroyWindow(hw); return 0; }
        break;
    case WM_CLOSE:
        d = (MethodDlg *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (d) d->resultIndex = -1;
        DestroyWindow(hw);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

static void registerMethodClass(void) {
    static int reg = 0;
    if (reg) return;
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = methodDlgProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = windowBgBrush();
    wc.lpszClassName = L"UniExtractMethodDlg";
    RegisterClassW(&wc);
    reg = 1;
}

int guiMethodSelect(const WCHAR *title, const WCHAR *const *options, int count, const WCHAR *arcdisp) {
    if (g_app.sMethodSelectOverride[0] && _wtoi(g_app.sMethodSelectOverride) > 0) {
        int v = _wtoi(g_app.sMethodSelectOverride);
        Cout(L"Method select override active, selected choice %d", v);
        return v;
    }
    if (g_app.silentmode) {
        Cout(L"Extractor selected automatically - run again in normal mode if not extracted correctly");
        return 1;
    }
    deleteTrayMessageBox();
    registerMethodClass();
    MethodDlg d;
    memset(&d, 0, sizeof(d));
    d.title = title;
    WCHAR hdr[512];
    _snwprintf(hdr, COUNT_OF(hdr), L"%s", langGet1(L"METHOD_HEADER", title));
    d.header = _wcsdup(hdr);
    WCHAR txt[512];
    _snwprintf(txt, COUNT_OF(txt), L"%s", langGet1(L"METHOD_TEXT_LABEL", title));
    d.text = _wcsdup(txt);
    d.options = options;
    d.count = count;
    d.listMode = 0;

    ensureGuiFonts();
    d.width = 340;
    d.height = 140 + count * 24 + 40;
    HWND hw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"UniExtractMethodDlg", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, S(d.width), S(d.height), g_hMain, NULL, GetModuleHandleW(NULL), &d);
    centerWindow(hw, g_hMain);
    modalLoop(hw, g_hMain);
    free((void *)d.header);
    free((void *)d.text);
    if (d.resultIndex < 0) {
        if (g_app.createdir) RemoveDirectoryW(g_app.outdir);
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    }
    Cout(L"Selected method: %d", d.resultIndex);
    return d.resultIndex;
}

const WCHAR *guiMethodSelectList(const WCHAR *title, const WCHAR *const *entries, int count, const WCHAR *standard, const WCHAR *textKey) {
    static WCHAR result[512];
    result[0] = 0;

    if (g_app.sMethodSelectOverride[0] && _wtoi(g_app.sMethodSelectOverride) > 0) {
        int idx = _wtoi(g_app.sMethodSelectOverride) - 1;
        if (idx < 1) return NULL;
        if (idx > count) {
            Cout(L"Invalid method select override: index is %d, but only %d choices available", idx, count);
            return NULL;
        }
        Cout(L"Method select override active, selected option %d", idx);
        strCopy(result, COUNT_OF(result), entries[idx - 1]);
        return result;
    }
    if (g_app.silentmode) return NULL;

    registerMethodClass();
    MethodDlg d;
    memset(&d, 0, sizeof(d));
    d.title = title;
    WCHAR txt[1024];
    _snwprintf(txt, COUNT_OF(txt), L"%s", langGet3(textKey, g_app.filenamefull, standard ? standard : L"", langGet(L"CANCEL_BUT")));
    d.text = _wcsdup(txt);
    d.options = entries;
    d.count = count;
    d.listMode = 1;
    d.standard = standard;

    ensureGuiFonts();
    d.width = 274;
    d.height = 460;
    HWND hw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"UniExtractMethodDlg", title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX,
                              0, 0, S(d.width), S(d.height), g_hMain, NULL, GetModuleHandleW(NULL), &d);
    centerWindow(hw, g_hMain);
    modalLoop(hw, g_hMain);
    free((void *)d.text);
    if (d.resultIndex < 0) return NULL;
    if (d.hasResultText) {
        strCopy(result, COUNT_OF(result), d.resultText);
        return result;
    }
    return NULL;
}

/* ---------------- preferences dialog ---------------- */
typedef struct {
    HWND hwnd;
    HWND langCombo;
    HWND history, appendext, checkUnicode, logOpt, freeSpace, warnExec, extractVideo, rememberPos, nightly;
    HWND hideTray, hideStatus, hideStatusFull, openFolder;
    HWND delKeep, delAsk, delDelete, deleteAdditional;
    HWND interval;
    WCHAR **langs;
    int langCount;
    int width, height;
} PrefsCtx;

static HWND prefsCheck(PrefsCtx *p, HWND hw, const WCHAR *key, int checked, int *y) {
    HWND c = mkCtrl(L"BUTTON", langGet(key), BS_AUTOCHECKBOX, 16, *y, 420, 20, hw, 0);
    if (checked) SendMessageW(c, BM_SETCHECK, BST_CHECKED, 0);
    *y += 24;
    return c;
}

static LRESULT CALLBACK prefsProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    PrefsCtx *p = (PrefsCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORSTATIC: return handleStaticColor(hw, wp);
    case WM_NCCREATE:
        SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        return TRUE;
    case WM_CREATE: {
        p = (PrefsCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        int y = 16;
        mkCtrl(L"STATIC", langGet(L"PREFS_UNIEXTRACT_OPTS_LABEL"), SS_LEFT, 16, y, 300, 18, hw, 0);
        y += 26;
        mkCtrl(L"STATIC", langGet(L"PREFS_LANG_LABEL"), SS_LEFT, 16, y + 3, 110, 18, hw, 0);
        p->langCombo = mkCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 132, y, 220, 240, hw, 100);
        for (int i = 0; i < p->langCount; ++i) SendMessageW(p->langCombo, CB_ADDSTRING, 0, (LPARAM)p->langs[i]);
        SendMessageW(p->langCombo, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)g_app.language);
        y += 32;
        p->history = prefsCheck(p, hw, L"PREFS_HISTORY_LABEL", g_app.history, &y);
        p->appendext = prefsCheck(p, hw, L"PREFS_APPEND_EXT_LABEL", g_app.appendext, &y);
        p->checkUnicode = prefsCheck(p, hw, L"PREFS_CHECK_UNICODE_LABEL", g_app.checkUnicode, &y);
        p->logOpt = prefsCheck(p, hw, L"PREFS_LOG_LABEL", g_app.bOptCreateLog, &y);
        p->freeSpace = prefsCheck(p, hw, L"PREFS_CHECK_FREE_SPACE_LABEL", g_app.bOptCheckFreeSpace, &y);
        p->warnExec = prefsCheck(p, hw, L"PREFS_WARN_EXECUTE_LABEL", g_app.bOptWarnExecute, &y);
        p->extractVideo = prefsCheck(p, hw, L"PREFS_VIDEOTRACK_LABEL", g_app.bOptExtractVideo, &y);
        p->rememberPos = prefsCheck(p, hw, L"PREFS_WINDOW_POSITION_LABEL", g_app.bOptRememberGuiSizePosition, &y);
        p->nightly = prefsCheck(p, hw, L"PREFS_BETA_UPDATES_LABEL", g_app.bOptNightlyUpdates, &y);
        p->hideTray = prefsCheck(p, hw, L"PREFS_HIDE_TRAY_LABEL", g_app.bOptNoTrayIcon, &y);
        p->hideStatus = prefsCheck(p, hw, L"PREFS_HIDE_STATUS_LABEL", g_app.bOptNoStatusBox, &y);
        p->hideStatusFull = prefsCheck(p, hw, L"PREFS_HIDE_STATUS_FULLSCREEN_LABEL", g_app.bOptHideStatusBoxIfFullscreen, &y);
        p->openFolder = prefsCheck(p, hw, L"PREFS_OPEN_FOLDER_LABEL", g_app.bOptOpenOutDir, &y);
        mkCtrl(L"STATIC", langGet(L"PREFS_UPDATEINTERVAL_LABEL"), SS_LEFT, 16, y + 3, 150, 18, hw, 0);
        p->interval = mkCtrl(L"EDIT", L"", WS_BORDER | ES_NUMBER, 172, y, 60, 22, hw, 101);
        WCHAR iv[16];
        _snwprintf(iv, COUNT_OF(iv), L"%d", g_app.iOptUpdateInterval);
        SetWindowTextW(p->interval, iv);
        y += 34;

        mkCtrl(L"STATIC", langGet(L"PREFS_SOURCE_FILES_LABEL"), SS_LEFT, 16, y, 200, 18, hw, 0); y += 22;
        p->delKeep = mkCtrl(L"BUTTON", langGet(L"PREFS_SOURCE_FILES_OPT_KEEP"), BS_AUTORADIOBUTTON | WS_GROUP, 24, y, 380, 20, hw, 0); y += 22;
        p->delAsk = mkCtrl(L"BUTTON", langGet(L"PREFS_SOURCE_FILES_OPT_ASK"), BS_AUTORADIOBUTTON, 24, y, 380, 20, hw, 0); y += 22;
        p->delDelete = mkCtrl(L"BUTTON", langGet(L"PREFS_SOURCE_FILES_OPT_DELETE"), BS_AUTORADIOBUTTON, 24, y, 380, 20, hw, 0); y += 28;
        SendMessageW(g_app.eOptDeleteSourceFile == OPTION_DELETE ? p->delDelete :
                     g_app.eOptDeleteSourceFile == OPTION_ASK ? p->delAsk : p->delKeep, BM_SETCHECK, BST_CHECKED, 0);

        p->deleteAdditional = mkCtrl(L"BUTTON", langGet(L"PREFS_DELETE_ADDITIONAL_FILES_LABEL"), BS_AUTOCHECKBOX,
                                     16, y, 420, 20, hw, 0);
        if (g_app.iCleanup == OPTION_DELETE) SendMessageW(p->deleteAdditional, BM_SETCHECK, BST_CHECKED, 0);
        y += 36;

        mkCtrl(L"BUTTON", langGet(L"OK_BUT"), BS_DEFPUSHBUTTON, 280, y, 80, 26, hw, IDOK);
        mkCtrl(L"BUTTON", langGet(L"CANCEL_BUT"), BS_PUSHBUTTON, 370, y, 80, 26, hw, IDCANCEL);
        p->height = y + 46;
        SetWindowPos(hw, NULL, 0, 0, S(p->width), S(p->height), SWP_NOMOVE | SWP_NOZORDER);
        centerWindow(hw, g_hMain);
        return 0;
    }
    case WM_COMMAND:
        p = (PrefsCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (LOWORD(wp) == IDOK) {
            WCHAR buf[128];
            GetWindowTextW(p->langCombo, buf, COUNT_OF(buf));
            if (buf[0]) strCopy(g_app.language, COUNT_OF(g_app.language), buf);
            g_app.history = SendMessageW(p->history, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.appendext = SendMessageW(p->appendext, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.checkUnicode = SendMessageW(p->checkUnicode, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptCreateLog = SendMessageW(p->logOpt, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptCheckFreeSpace = SendMessageW(p->freeSpace, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptWarnExecute = SendMessageW(p->warnExec, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptExtractVideo = SendMessageW(p->extractVideo, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptRememberGuiSizePosition = SendMessageW(p->rememberPos, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptNightlyUpdates = SendMessageW(p->nightly, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptNoTrayIcon = SendMessageW(p->hideTray, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptNoStatusBox = SendMessageW(p->hideStatus, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptHideStatusBoxIfFullscreen = SendMessageW(p->hideStatusFull, BM_GETCHECK, 0, 0) == BST_CHECKED;
            g_app.bOptOpenOutDir = SendMessageW(p->openFolder, BM_GETCHECK, 0, 0) == BST_CHECKED;
            GetWindowTextW(p->interval, buf, COUNT_OF(buf));
            g_app.iOptUpdateInterval = _wtoi(buf);
            if (g_app.iOptUpdateInterval < 1) g_app.iOptUpdateInterval = 1;
            if (SendMessageW(p->delDelete, BM_GETCHECK, 0, 0) == BST_CHECKED) g_app.eOptDeleteSourceFile = OPTION_DELETE;
            else if (SendMessageW(p->delAsk, BM_GETCHECK, 0, 0) == BST_CHECKED) g_app.eOptDeleteSourceFile = OPTION_ASK;
            else g_app.eOptDeleteSourceFile = OPTION_KEEP;
            g_app.iCleanup = SendMessageW(p->deleteAdditional, BM_GETCHECK, 0, 0) == BST_CHECKED ? OPTION_DELETE : OPTION_MOVE;
            strCopy(g_app.sUpdateURL, COUNT_OF(g_app.sUpdateURL), g_app.bOptNightlyUpdates ? URL_UPDATE_NIGHTLY : URL_UPDATE_STABLE);
            writePrefs();
            savePrefInt(L"extract", g_app.extract);
            savePrefInt(L"silentmode", g_app.silentmode);
            savePrefInt(L"keepopen", g_app.bOptKeepOpen);
            DestroyWindow(hw);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hw); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hw);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

void guiPrefs(void) {
    static int reg = 0;
    if (!reg) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = prefsProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = windowBgBrush();
        wc.lpszClassName = L"UniExtractPrefs";
        RegisterClassW(&wc);
        reg = 1;
    }
    ensureGuiFonts();
    Cout(L"Creating preferences GUI");
    PrefsCtx p;
    memset(&p, 0, sizeof(p));
    getLanguageList(&p.langs, &p.langCount);
    p.width = 470;
    p.height = 560;
    HWND hw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"UniExtractPrefs", langGet(L"PREFS_TITLE_LABEL"),
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, S(p.width), S(p.height), g_hMain, NULL,
                              GetModuleHandleW(NULL), &p);
    centerWindow(hw, g_hMain);
    modalLoop(hw, g_hMain);
    for (int i = 0; i < p.langCount; ++i) free(p.langs[i]);
    free(p.langs);
}

/* ---------------- batch dialog ---------------- */
void guiBatchShow(void) {
    getBatchQueue();
    StrBuf sb;
    sbInit(&sb);
    for (int i = 0; i < g_app.queueCount; ++i) {
        sbAppend(&sb, g_app.queue[i]);
        sbAppend(&sb, L"\r\n");
    }
    showSimpleDlg(langGet(L"MENU_FILE_SHOW_LABEL"), sb.len ? sbStr(&sb) : L"(empty)", NULL, 0, 0);
    sbFree(&sb);
}

void guiBatchClear(void) {
    fileDeleteRetry(g_app.batchQueue, 0);
    for (int i = 0; i < g_app.queueCount; ++i) free(g_app.queue[i]);
    free(g_app.queue);
    g_app.queue = NULL;
    g_app.queueCount = 0;
    enableBatchMode(0);
}

void guiBatchAddDirectory(const WCHAR *dir) {
    Cout(L"Adding directory to batch queue: %s", dir);
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        WCHAR full[PATHBUF];
        pathJoin(full, PATHBUF, dir, fd.cFileName);
        WCHAR saved[PATHBUF];
        strCopy(saved, PATHBUF, g_app.file);
        strCopy(g_app.file, PATHBUF, full);
        addToBatch();
        strCopy(g_app.file, PATHBUF, saved);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    getBatchQueue();
}

/* ---------------- warn execute dialog ---------------- */
typedef struct { int result; HWND remember; } WarnCtx;

static LRESULT CALLBACK warnProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    WarnCtx *c = (WarnCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORSTATIC: return handleStaticColor(hw, wp);
    case WM_NCCREATE:
        SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        return TRUE;
    case WM_CREATE:
        c = (WarnCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        mkCtrl(L"STATIC", langGet(L"WARN_EXECUTE"), SS_LEFT, 16, 16, 380, 80, hw, 0);
        c->remember = mkCtrl(L"BUTTON", langGet(L"CHECKBOX_DONT_ASK_AGAIN"), BS_AUTOCHECKBOX, 16, 104, 220, 20, hw, 0);
        mkCtrl(L"BUTTON", langGet(L"CONTINUE_BUT"), BS_DEFPUSHBUTTON, 220, 130, 90, 26, hw, IDOK);
        mkCtrl(L"BUTTON", langGet(L"CANCEL_BUT"), BS_PUSHBUTTON, 320, 130, 80, 26, hw, IDCANCEL);
        return 0;
    case WM_COMMAND:
        c = (WarnCtx *)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (LOWORD(wp) == IDOK) {
            c->result = 1;
            if (SendMessageW(c->remember, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                g_app.bOptWarnExecute = 0;
                savePrefInt(L"warnexecute", 0);
            }
            DestroyWindow(hw);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { c->result = 0; DestroyWindow(hw); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hw);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

int guiWarnExecute(void) {
    static int reg = 0;
    if (!reg) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = warnProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = windowBgBrush();
        wc.lpszClassName = L"UniExtractWarn";
        RegisterClassW(&wc);
        reg = 1;
    }
    WarnCtx c = { 0, NULL };
    ensureGuiFonts();
    HWND hw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"UniExtractWarn", APP_TITLE, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, S(420), S(200), g_hMain, NULL, GetModuleHandleW(NULL), &c);
    centerWindow(hw, g_hMain);
    modalLoop(hw, g_hMain);
    return c.result;
}

/* ---------------- first start / plugins / uninstall / context menu ---------------- */
void guiFirstStart(void) {
    showSimpleDlg(langGet(L"FIRSTSTART_TITLE"), langGet(L"FIRSTSTART_PAGE1"), NULL, 0, 0);
}

void guiPlugins(HWND parent, const WCHAR *selection) {
    (void)parent; (void)selection;
    showSimpleDlg(APP_NAME L" - Plugins",
                  L"Plugin manager is not yet available in the C port.\r\n"
                  L"Place plugin executables in the bin directory manually.\r\n"
                  L"See docs/ for the list of supported helper binaries.",
                  NULL, 0, 0);
}

void guiUninstall(void) {
    if (!g_app.silentmode) {
        if (MessageBoxW(NULL, langGet(L"UNINSTALL_LABEL"), langGet(L"UNINSTALL_TITLE"), MB_ICONQUESTION | MB_YESNO) != IDYES)
            return;
    }
    /* remove context menu entries */
    guiContextMenu();
    if (!g_app.silentmode)
        guiMessage(MB_ICONINFORMATION, APP_TITLE, L"UniExtract settings and program files were not deleted automatically.\r\nDelete the program directory manually if desired.");
    terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
}

void guiContextMenu(void) {
    /* registry based shell integration */
    HKEY hk = HKEY_CURRENT_USER;
    WCHAR sub[512];
    _snwprintf(sub, COUNT_OF(sub), L"Software\\Classes\\*\\shell\\uniextract_files");
    if (g_app.addassocenabled) {
        WCHAR exe[PATHBUF];
        _snwprintf(exe, PATHBUF, L"\"%s\\UniExtract.exe\" \"%%1\"", g_app.exeDir);
        regWriteStr(hk, sub, L"", langGet(L"EXTRACT_FILES"));
        regWriteStr(hk, sub, L"Icon", L"UniExtract.exe,0");
        WCHAR cmdKey[512];
        _snwprintf(cmdKey, COUNT_OF(cmdKey), L"%s\\command", sub);
        regWriteStr(hk, cmdKey, L"", exe);
    } else {
        regDeleteKeyTree(hk, sub);
    }
}

/* ---------------- main window ---------------- */
static int g_minTrackW = 0, g_minTrackH = 0;
static HWND g_hTip = NULL;
static int g_fileIsCombo = 0, g_dirIsCombo = 0;
static int g_comboHLogical = 18;
static int g_fileLabelW = 120, g_destLabelW = 90;
static int g_extractRadioW = 45, g_lockW = 45;
static void updateBatchMenu(HWND hw);
static void layoutMain(HWND hw);

static BOOL CALLBACK setFontProc(HWND child, LPARAM lp) {
    (void)lp;
    SendMessageW(child, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    return TRUE;
}

static void recalcMinTrack(HWND hw) {
    int clientW = S(344), clientH = S(136);
    DWORD style = (DWORD)GetWindowLongPtrW(hw, GWL_STYLE);
    DWORD exStyle = (DWORD)GetWindowLongPtrW(hw, GWL_EXSTYLE);
    RECT rc = { 0, 0, clientW, clientH };
    AdjustWindowRectEx(&rc, style, TRUE, exStyle);
    g_minTrackW = rc.right - rc.left;
    g_minTrackH = rc.bottom - rc.top;
}

/* logical 96-dpi layout constants derived from the AutoIt CreateGUI() layout */
#define ML_LEFT      10
#define ML_TOP       8
#define ML_LABEL_H   14
#define ML_INPUT_W   290
#define ML_BROWSE_W  25
#define ML_BTN_W     79
#define ML_BTN_H     20
#define ML_BTN_Y     109
#define ML_BTN_X_OK  30
#define ML_BTN_X_CAN 128
#define ML_BTN_X_BAT 223

static void layoutMain(HWND hw) {
    RECT rc;
    GetClientRect(hw, &rc);
    int cw = rc.right, ch = rc.bottom;
    int left = S(ML_LEFT), top = S(ML_TOP);
    int labelH = S(ML_LABEL_H);
    int browseW = S(ML_BROWSE_W);
    int comboH = S(g_comboHLogical);
    int comboY = top + labelH + S(3);
    int destY = comboY + comboH + S(14);
    int dirY = destY + labelH + S(1);
    int btnY = ch - S(7) - S(ML_BTN_H);

    int browseX = cw - S(15) - browseW;
    int inputW = browseX - S(4) - left;
    if (inputW < S(80)) inputW = S(80);

    /* Row 1: label + extract/scan radios */
    MoveWindow(GetDlgItem(hw, IDC_MAIN_FILE_LABEL), left, top, S(g_fileLabelW), labelH, TRUE);
    int rx = left + S(g_fileLabelW) + S(6);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_EXTRACT), rx, top, S(g_extractRadioW), labelH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_SCAN), rx + S(g_extractRadioW) + S(10), top, S(100), labelH, TRUE);

    int ctrlH = g_fileIsCombo ? S(200) : comboH;

    /* Row 2: file input + browse */
    MoveWindow(GetDlgItem(hw, IDC_MAIN_FILE_EDIT), left, comboY, inputW, ctrlH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_FILE_BROWSE), browseX, comboY, browseW, comboH, TRUE);

    /* Row 3: destination label + lock checkbox */
    MoveWindow(GetDlgItem(hw, IDC_MAIN_DIR_LABEL), left, destY, S(g_destLabelW), labelH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_LOCK), left + S(g_destLabelW) + S(6), destY - S(2), S(g_lockW), labelH, TRUE);

    /* Row 4: destination input + browse */
    MoveWindow(GetDlgItem(hw, IDC_MAIN_DIR_EDIT), left, dirY, inputW, ctrlH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_DIR_BROWSE), browseX, dirY, browseW, comboH, TRUE);

    /* Row 5: buttons */
    int btnH = S(ML_BTN_H), btnW = S(ML_BTN_W);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_OK), S(ML_BTN_X_OK), btnY, btnW, btnH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_CANCEL), S(ML_BTN_X_CAN), btnY, btnW, btnH, TRUE);
    MoveWindow(GetDlgItem(hw, IDC_MAIN_BATCH), S(ML_BTN_X_BAT), btnY, btnW, btnH, TRUE);
}

static void populateHistoryCombo(HWND combo, const WCHAR *section, const WCHAR *current) {
    if (!combo) return;
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    StrBuf h;
    sbInit(&h);
    readHist(section, &h);
    if (h.len) {
        WCHAR *copy = _wcsdup(sbStr(&h));
        WCHAR *ctx = NULL;
        WCHAR *tok = wcstok(copy, L"|", &ctx);
        while (tok) {
            SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)tok);
            tok = wcstok(NULL, L"|", &ctx);
        }
        free(copy);
    }
    sbFree(&h);
    if (current && current[0]) {
        int idx = (int)SendMessageW(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)current);
        if (idx == CB_ERR) idx = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)current);
        SendMessageW(combo, CB_SETCURSEL, (WPARAM)idx, 0);
        SetWindowTextW(combo, current);
    }
}

static void fillFromFile(const WCHAR *file) {
    SetWindowTextW(GetDlgItem(g_hMain, IDC_MAIN_FILE_EDIT), file);
    g_app.bOptLockOutputDirectory = IsDlgButtonChecked(g_hMain, IDC_MAIN_LOCK) == BST_CHECKED;
    if (!g_app.bOptLockOutputDirectory) {
        strCopy(g_app.file, PATHBUF, file);
        filenameParse(file);
        SetWindowTextW(GetDlgItem(g_hMain, IDC_MAIN_DIR_EDIT), g_app.initoutdir);
    }
}

static void mainBrowseFile(HWND hw) {
    WCHAR buf[PATHBUF * 4] = { 0 };
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hw;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = COUNT_OF(buf);
    ofn.lpstrFilter = L"All files (*.*)\0*.*\0";
    ofn.lpstrTitle = langGet(L"OPEN_FILE");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_ALLOWMULTISELECT;
    if (GetOpenFileNameW(&ofn)) {
        if (buf[wcslen(buf) + 1]) {
            WCHAR dir[PATHBUF];
            strCopy(dir, PATHBUF, buf);
            const WCHAR *p = buf + wcslen(buf) + 1;
            int count = 0;
            while (*p) {
                WCHAR full[PATHBUF];
                pathJoin(full, PATHBUF, dir, p);
                if (count == 0) fillFromFile(full);
                strCopy(g_app.file, PATHBUF, full);
                addToBatch();
                count++;
                p += wcslen(p) + 1;
            }
            updateBatchMenu(hw);
        } else {
            fillFromFile(buf);
        }
    }
}

static void mainBrowseDir(HWND hw) {
    BROWSEINFOW bi;
    memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = hw;
    bi.lpszTitle = langGet(L"EXTRACT_TO");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        WCHAR dir[PATHBUF];
        if (SHGetPathFromIDListW(pidl, dir)) SetWindowTextW(GetDlgItem(hw, IDC_MAIN_DIR_EDIT), dir);
        CoTaskMemFree(pidl);
    }
}

static void mainOnOk(HWND hw) {
    WCHAR file[PATHBUF], dir[PATHBUF];
    GetWindowTextW(GetDlgItem(hw, IDC_MAIN_FILE_EDIT), file, PATHBUF);
    strTrim(file);
    if (!file[0] || !pathExists(file)) {
        guiMessage(MB_ICONWARNING, APP_TITLE, langGet1(L"INVALID_FILE", file));
        return;
    }
    g_app.extract = IsDlgButtonChecked(hw, IDC_MAIN_EXTRACT) == BST_CHECKED;
    g_app.bOptLockOutputDirectory = IsDlgButtonChecked(hw, IDC_MAIN_LOCK) == BST_CHECKED;
    savePrefInt(L"extract", g_app.extract);
    savePrefInt(L"keepoutputdir", g_app.bOptLockOutputDirectory);

    GetWindowTextW(GetDlgItem(hw, IDC_MAIN_DIR_EDIT), dir, PATHBUF);
    strTrim(dir);

    if (pathIsDirectory(file)) {
        guiBatchAddDirectory(file);
        terminateApp(USTATUS_BATCH, NULL, NULL, NULL);
    }

    strCopy(g_app.file, PATHBUF, file);
    if (dir[0] && g_app.extract) {
        if (strEqI(dir, L"/sub") || strEqI(dir, L"/last")) strCopy(g_app.outdir, PATHBUF, dir);
        else pathFull(dir, g_app.outdir, PATHBUF);
    } else {
        g_app.outdir[0] = 0;
    }

    guiSavePosition();
    g_app.guiMainOpen = 0;
    g_app.guiStartExtract = 1;
    DestroyWindow(hw);
}

static int countLogs(void) {
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.logdir, L"*.log");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do { n++; } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

static void openMostRecentLog(void) {
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.logdir, L"*.log");
    WIN32_FIND_DATAW fd, best;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    best = fd;
    do {
        if (CompareFileTime(&fd.ftLastWriteTime, &best.ftLastWriteTime) > 0) best = fd;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    WCHAR path[PATHBUF];
    pathJoin(path, PATHBUF, g_app.logdir, best.cFileName);
    ShellExecuteW(NULL, L"open", path, NULL, NULL, SW_SHOW);
}

static void deleteAllLogs(void) {
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.logdir, L"*.log");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        WCHAR path[PATHBUF];
        pathJoin(path, PATHBUF, g_app.logdir, fd.cFileName);
        DeleteFileW(path);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void openTextFileWithEditor(const WCHAR *path) {
    ensureParentDir(path);
    if (!pathExists(path)) {
        HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            WORD bom = 0xFEFF;
            DWORD wr;
            WriteFile(h, &bom, 2, &wr, NULL);
            CloseHandle(h);
        }
    }
    ShellExecuteW(NULL, L"open", L"notepad.exe", path, NULL, SW_SHOW);
}

static void showStatsDialog(void) {
    WCHAR **keys = NULL, **vals = NULL;
    int n = 0;
    iniReadSection(g_app.prefs, L"Statistics", &keys, &vals, &n);
    StrBuf sb;
    sbInit(&sb);
    sbAppend(&sb, langGet(L"MENU_HELP_STATS_LABEL"));
    sbAppend(&sb, L"\r\n\r\n");
    for (int i = 0; i < n; ++i) {
        sbAppend(&sb, keys[i]);
        sbAppend(&sb, L": ");
        sbAppend(&sb, vals[i]);
        sbAppend(&sb, L"\r\n");
    }
    if (n == 0) sbAppend(&sb, L"(empty)");
    showSimpleDlg(APP_NAME L" - " L"Statistics", sbStr(&sb), NULL, 0, 0);
    sbFree(&sb);
    iniFreeSection(keys, vals, n);
}

static void updateBatchMenu(HWND hw) {
    HMENU menu = GetMenu(hw);
    if (!menu) return;
    UINT enable = g_app.batchEnabled ? MF_ENABLED : MF_GRAYED;
    EnableMenuItem(menu, CMD_FILE_SHOWBATCH, MF_BYCOMMAND | enable);
    EnableMenuItem(menu, CMD_FILE_CLEARBATCH, MF_BYCOMMAND | enable);
    int logs = countLogs();
    WCHAR num[16], label[128];
    _snwprintf(num, COUNT_OF(num), L"%d", logs);
    _snwprintf(label, COUNT_OF(label), L"%s", langGet1(L"MENU_FILE_LOG_LABEL", num));
    ModifyMenuW(menu, CMD_FILE_DELLOGS, MF_BYCOMMAND | MF_STRING | (logs > 0 ? MF_ENABLED : MF_GRAYED), CMD_FILE_DELLOGS, label);
    DrawMenuBar(hw);
}

static void updateScanModeUi(HWND hw) {
    int extracting = IsDlgButtonChecked(hw, IDC_MAIN_EXTRACT) == BST_CHECKED;
    int en = extracting ? TRUE : FALSE;
    EnableWindow(GetDlgItem(hw, IDC_MAIN_DIR_EDIT), en);
    EnableWindow(GetDlgItem(hw, IDC_MAIN_DIR_BROWSE), en);
    EnableWindow(GetDlgItem(hw, IDC_MAIN_DIR_LABEL), en);
    EnableWindow(GetDlgItem(hw, IDC_MAIN_LOCK), en);
    g_app.extract = extracting;
    savePrefInt(L"extract", g_app.extract);
}

static void setCheckMenu(HWND hw, UINT id, int checked) {
    HMENU menu = GetMenu(hw);
    if (menu) CheckMenuItem(menu, id, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
}

static void mainSyncOutdirFromFile(HWND hw) {
    if (IsDlgButtonChecked(hw, IDC_MAIN_LOCK) == BST_CHECKED) return;
    WCHAR file[PATHBUF];
    GetWindowTextW(GetDlgItem(hw, IDC_MAIN_FILE_EDIT), file, PATHBUF);
    strTrim(file);
    if (file[0] && pathExists(file) && !pathIsDirectory(file)) {
        strCopy(g_app.file, PATHBUF, file);
        filenameParse(file);
        SetWindowTextW(GetDlgItem(hw, IDC_MAIN_DIR_EDIT), g_app.initoutdir);
    }
}

static LRESULT CALLBACK mainWndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CTLCOLORSTATIC: return handleStaticColor(hw, wp);
    case WM_CREATE: {
        ensureGuiFonts();
        int fontH = MulDiv(9, g_dpi, 72);

        /* dynamic widths matching AutoIt's auto-sized labels (logical units) */
        g_fileLabelW = measureTextPhys(langGet(L"MAIN_FILE_LABEL"), g_hFont) + fontH / 2;
        g_destLabelW = measureTextPhys(langGet(L"MAIN_DEST_DIR_LABEL"), g_hFont) + fontH / 2;
        g_extractRadioW = measureTextPhys(langGet(L"TERM_EXTRACT"), g_hFont) + 15;
        g_lockW = measureTextPhys(langGet(L"MAIN_DIRECTORY_LOCK"), g_hFont) + 19;

        g_fileIsCombo = g_app.history;
        g_dirIsCombo = g_app.history;
        DWORD editStyle = g_fileIsCombo
            ? (CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP)
            : (ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP);
        const WCHAR *editClass = g_fileIsCombo ? L"COMBOBOX" : L"EDIT";

        /* create in tab order */
        mkCtrl(L"STATIC", langGet(L"MAIN_FILE_LABEL"), SS_LEFT, ML_LEFT, ML_TOP,
               g_fileLabelW, ML_LABEL_H, hw, IDC_MAIN_FILE_LABEL);
        int rx = ML_LEFT + g_fileLabelW + 5;
        HWND ex = mkCtrl(L"BUTTON", langGet(L"TERM_EXTRACT"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
                         rx, ML_TOP, g_extractRadioW, ML_LABEL_H, hw, IDC_MAIN_EXTRACT);
        HWND sc = mkCtrl(L"BUTTON", langGet(L"TERM_SCAN"), BS_AUTORADIOBUTTON | WS_TABSTOP,
                         rx + g_extractRadioW + 10, ML_TOP, 100, ML_LABEL_H, hw, IDC_MAIN_SCAN);
        SendMessageW(g_app.extract ? ex : sc, BM_SETCHECK, BST_CHECKED, 0);

        HWND fileEdit = mkCtrl(editClass, L"", editStyle, ML_LEFT, ML_TOP + ML_LABEL_H + 3,
                               ML_INPUT_W, g_fileIsCombo ? 200 : ML_LABEL_H, hw, IDC_MAIN_FILE_EDIT);
        mkCtrl(L"BUTTON", L"...", BS_PUSHBUTTON | WS_TABSTOP, ML_LEFT + ML_INPUT_W + 4, ML_TOP + ML_LABEL_H + 3,
               ML_BROWSE_W, ML_LABEL_H, hw, IDC_MAIN_FILE_BROWSE);

        mkCtrl(L"STATIC", langGet(L"MAIN_DEST_DIR_LABEL"), SS_LEFT, ML_LEFT, 58,
               g_destLabelW, ML_LABEL_H, hw, IDC_MAIN_DIR_LABEL);
        HWND lock = mkCtrl(L"BUTTON", langGet(L"MAIN_DIRECTORY_LOCK"), BS_AUTOCHECKBOX | WS_TABSTOP,
                           ML_LEFT + g_destLabelW + 5, 56, g_lockW, ML_LABEL_H, hw, IDC_MAIN_LOCK);
        if (g_app.bOptLockOutputDirectory) SendMessageW(lock, BM_SETCHECK, BST_CHECKED, 0);
        HWND dirEdit = mkCtrl(editClass, L"", editStyle, ML_LEFT, 73,
                              ML_INPUT_W, g_fileIsCombo ? 200 : ML_LABEL_H, hw, IDC_MAIN_DIR_EDIT);
        mkCtrl(L"BUTTON", L"...", BS_PUSHBUTTON | WS_TABSTOP, ML_LEFT + ML_INPUT_W + 4, 73,
               ML_BROWSE_W, ML_LABEL_H, hw, IDC_MAIN_DIR_BROWSE);

        mkCtrl(L"BUTTON", langGet(L"OK_BUT"), BS_DEFPUSHBUTTON | WS_TABSTOP, ML_BTN_X_OK, ML_BTN_Y,
               ML_BTN_W, ML_BTN_H, hw, IDC_MAIN_OK);
        mkCtrl(L"BUTTON", langGet(L"CANCEL_BUT"), BS_PUSHBUTTON | WS_TABSTOP, ML_BTN_X_CAN, ML_BTN_Y,
               ML_BTN_W, ML_BTN_H, hw, IDC_MAIN_CANCEL);
        mkCtrl(L"BUTTON", langGet(L"BATCH_BUT"), BS_PUSHBUTTON | WS_TABSTOP, ML_BTN_X_BAT, ML_BTN_Y,
               ML_BTN_W, ML_BTN_H, hw, IDC_MAIN_BATCH);

        /* actual visible height of the combo box / edit control */
        if (g_fileIsCombo) {
            RECT cr;
            if (GetWindowRect(fileEdit, &cr) && g_scale > 0.0)
                g_comboHLogical = (int)((double)(cr.bottom - cr.top) / g_scale + 0.5);
            else
                g_comboHLogical = 18;
        } else {
            g_comboHLogical = ML_LABEL_H;
        }

        /* tooltip for lock checkbox */
        g_hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                 CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hw, NULL,
                                 GetModuleHandleW(NULL), NULL);
        if (g_hTip) {
            TOOLINFO ti;
            memset(&ti, 0, sizeof(ti));
            ti.cbSize = sizeof(ti);
            ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            ti.hwnd = hw;
            ti.uId = (UINT_PTR)lock;
            static WCHAR tipText[512];
            strCopy(tipText, COUNT_OF(tipText), langGet(L"MAIN_DIRECTORY_LOCK_TOOLTIP"));
            ti.lpszText = tipText;
            SendMessageW(g_hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
            SendMessageW(g_hTip, TTM_SETMAXTIPWIDTH, 0, S(320));
        }

        /* menu bar (mirrors AutoIt CreateGUI) */
        HMENU bar = CreateMenu();
        HMENU mFile = CreatePopupMenu();
        AppendMenuW(mFile, MF_STRING, CMD_FILE_OPEN, langGet(L"MENU_FILE_OPEN_LABEL"));
        AppendMenuW(mFile, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mFile, MF_STRING, CMD_FILE_KEEPOPEN, langGet1(L"MENU_FILE_KEEP_OPEN_LABEL", APP_NAME));
        AppendMenuW(mFile, MF_STRING, CMD_FILE_TOPMOST, langGet(L"PREFS_TOPMOST_LABEL"));
        AppendMenuW(mFile, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mFile, MF_STRING, CMD_FILE_SHOWBATCH, langGet(L"MENU_FILE_SHOW_LABEL"));
        AppendMenuW(mFile, MF_STRING, CMD_FILE_CLEARBATCH, langGet(L"MENU_FILE_CLEAR_LABEL"));
        AppendMenuW(mFile, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mFile, MF_STRING, CMD_FILE_OPENLOG, langGet(L"MENU_FILE_LOG_OPEN_LABEL"));
        AppendMenuW(mFile, MF_STRING, CMD_FILE_OPENLOGDIR, langGet(L"MENU_FILE_LOG_FOLDER_OPEN_LABEL"));
        AppendMenuW(mFile, MF_STRING, CMD_FILE_DELLOGS, langGet1(L"MENU_FILE_LOG_LABEL", L"0"));
        AppendMenuW(mFile, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mFile, MF_STRING, CMD_FILE_QUIT, langGet(L"MENU_FILE_QUIT_LABEL"));
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)mFile, langGet(L"MENU_FILE_LABEL"));

        HMENU mEdit = CreatePopupMenu();
        AppendMenuW(mEdit, MF_STRING, CMD_EDIT_SILENT, langGet(L"MENU_EDIT_SILENT_MODE_LABEL"));
        AppendMenuW(mEdit, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mEdit, MF_STRING, CMD_EDIT_PASSWORDS, langGet(L"MENU_EDIT_PASSWORD_LABEL"));
        AppendMenuW(mEdit, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mEdit, MF_STRING, CMD_EDIT_CONTEXT, langGet(L"MENU_EDIT_CONTEXT_LABEL"));
        AppendMenuW(mEdit, MF_STRING, CMD_EDIT_PREFS, langGet(L"MENU_EDIT_PREFS_LABEL"));
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)mEdit, langGet(L"MENU_EDIT_LABEL"));

        HMENU mHelp = CreatePopupMenu();
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_UPDATE, langGet(L"MENU_HELP_UPDATE_LABEL"));
        AppendMenuW(mHelp, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_FEEDBACK, langGet(L"MENU_HELP_FEEDBACK_LABEL"));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_PLUGINS, langGet(L"MENU_HELP_PLUGINS_LABEL"));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_FIRSTSTART, langGet(L"FIRSTSTART_TITLE"));
        AppendMenuW(mHelp, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_WEB1, langGet1(L"MENU_HELP_WEB_LABEL", APP_NAME));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_WEB2, langGet1(L"MENU_HELP_WEB_LABEL", APP_NAME L" 2"));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_GITHUB, langGet1(L"MENU_HELP_GITHUB_LABEL", APP_NAME L" 2"));
        AppendMenuW(mHelp, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_STATS, langGet(L"MENU_HELP_STATS_LABEL"));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_PROGDIR, langGet(L"MENU_HELP_PROGDIR_LABEL"));
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_CONFIG, langGet(L"MENU_HELP_CONFIGFILE_LABEL"));
        AppendMenuW(mHelp, MF_SEPARATOR, 0, NULL);
        AppendMenuW(mHelp, MF_STRING, CMD_HELP_ABOUT, langGet(L"MENU_HELP_ABOUT_LABEL"));
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)mHelp, langGet(L"MENU_HELP_LABEL"));
        SetMenu(hw, bar);

        setCheckMenu(hw, CMD_FILE_KEEPOPEN, g_app.bOptKeepOpen);
        setCheckMenu(hw, CMD_FILE_TOPMOST, g_app.iTopmost != 0);
        setCheckMenu(hw, CMD_EDIT_SILENT, g_app.silentmode);

        /* history combos */
        if (g_fileIsCombo) populateHistoryCombo(fileEdit, HISTORY_FILE, g_app.file[0] ? g_app.file : NULL);
        if (g_dirIsCombo) populateHistoryCombo(dirEdit, HISTORY_DIR, NULL);

        DragAcceptFiles(hw, TRUE);
        layoutMain(hw);
        updateBatchMenu(hw);
        updateScanModeUi(hw);
        return 0;
    }
    case WM_SIZE:
        layoutMain(hw);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        if (g_minTrackW > 0 && g_minTrackH > 0) {
            mmi->ptMinTrackSize.x = g_minTrackW;
            mmi->ptMinTrackSize.y = g_minTrackH;
        }
        return 0;
    }
    case WM_DPICHANGED: {
        UINT newDpi = HIWORD(wp);
        if (newDpi >= 96) {
            g_dpi = (int)newDpi;
            g_scale = (double)g_dpi / 96.0;
            destroyGuiFonts();
            ensureGuiFonts();
            EnumChildWindows(hw, setFontProc, 0);
            recalcMinTrack(hw);
            RECT *sug = (RECT *)lp;
            SetWindowPos(hw, NULL, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            layoutMain(hw);
        }
        return 0;
    }
    case WM_COMMAND: {
        UINT id = LOWORD(wp);
        UINT code = HIWORD(wp);
        if (id == IDC_MAIN_FILE_EDIT && (code == EN_CHANGE || code == CBN_EDITCHANGE || code == CBN_SELCHANGE)) {
            mainSyncOutdirFromFile(hw);
            return 0;
        }
        if (id == IDC_MAIN_DIR_EDIT && (code == CBN_EDITCHANGE || code == CBN_SELCHANGE)) return 0;
        switch (id) {
        case IDC_MAIN_EXTRACT:
        case IDC_MAIN_SCAN:
            updateScanModeUi(hw);
            return 0;
        case IDC_MAIN_LOCK:
            g_app.bOptLockOutputDirectory = IsDlgButtonChecked(hw, IDC_MAIN_LOCK) == BST_CHECKED;
            savePrefInt(L"keepoutputdir", g_app.bOptLockOutputDirectory);
            return 0;
        case IDC_MAIN_FILE_BROWSE: mainBrowseFile(hw); return 0;
        case IDC_MAIN_DIR_BROWSE: mainBrowseDir(hw); return 0;
        case IDC_MAIN_OK: mainOnOk(hw); return 0;
        case IDC_MAIN_BATCH: {
            WCHAR file[PATHBUF];
            GetWindowTextW(GetDlgItem(hw, IDC_MAIN_FILE_EDIT), file, PATHBUF);
            if (file[0]) {
                strCopy(g_app.file, PATHBUF, file);
                addToBatch();
                updateBatchMenu(hw);
                guiBatchShow();
            }
            return 0;
        }
        case IDC_MAIN_CANCEL:
            guiSavePosition();
            g_app.guiStartExtract = 0;
            g_app.guiMainOpen = 0;
            DestroyWindow(hw);
            return 0;
        case CMD_FILE_OPEN: mainBrowseFile(hw); return 0;
        case CMD_FILE_KEEPOPEN:
            g_app.bOptKeepOpen = !g_app.bOptKeepOpen;
            setCheckMenu(hw, CMD_FILE_KEEPOPEN, g_app.bOptKeepOpen);
            savePrefInt(L"keepopen", g_app.bOptKeepOpen);
            return 0;
        case CMD_FILE_TOPMOST:
            g_app.iTopmost = g_app.iTopmost ? 0 : WS_EX_TOPMOST;
            setCheckMenu(hw, CMD_FILE_TOPMOST, g_app.iTopmost != 0);
            SetWindowPos(hw, g_app.iTopmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE);
            savePrefInt(L"topmost", g_app.iTopmost > 0 ? 1 : 0);
            return 0;
        case CMD_FILE_SHOWBATCH: guiBatchShow(); return 0;
        case CMD_FILE_CLEARBATCH: guiBatchClear(); updateBatchMenu(hw); return 0;
        case CMD_FILE_OPENLOG: openMostRecentLog(); return 0;
        case CMD_FILE_OPENLOGDIR:
            ensureDir(g_app.logdir);
            ShellExecuteW(NULL, L"open", g_app.logdir, NULL, NULL, SW_SHOW);
            return 0;
        case CMD_FILE_DELLOGS: deleteAllLogs(); updateBatchMenu(hw); return 0;
        case CMD_FILE_QUIT:
            guiSavePosition();
            g_app.guiStartExtract = 0;
            g_app.guiMainOpen = 0;
            DestroyWindow(hw);
            return 0;
        case CMD_EDIT_SILENT:
            g_app.silentmode = !g_app.silentmode;
            setCheckMenu(hw, CMD_EDIT_SILENT, g_app.silentmode);
            savePrefInt(L"silentmode", g_app.silentmode);
            return 0;
        case CMD_EDIT_PASSWORDS:
            openTextFileWithEditor(g_app.sPasswordFile);
            return 0;
        case CMD_EDIT_CONTEXT: guiContextMenu(); return 0;
        case CMD_EDIT_PREFS:
            guiPrefs();
            setCheckMenu(hw, CMD_EDIT_SILENT, g_app.silentmode);
            setCheckMenu(hw, CMD_FILE_KEEPOPEN, g_app.bOptKeepOpen);
            setCheckMenu(hw, CMD_FILE_TOPMOST, g_app.iTopmost != 0);
            return 0;
        case CMD_HELP_UPDATE: checkUpdate(UPDATEMSG_PROMPT, 0, UPDATE_ALL, 1); return 0;
        case CMD_HELP_FEEDBACK:
            ShellExecuteW(NULL, L"open", URL_GITHUB L"/issues/new/choose", NULL, NULL, SW_SHOW);
            return 0;
        case CMD_HELP_PLUGINS: guiPlugins(hw, NULL); return 0;
        case CMD_HELP_FIRSTSTART: guiFirstStart(); return 0;
        case CMD_HELP_WEB1: ShellExecuteW(NULL, L"open", URL_WEBSITE_ORIGINAL, NULL, NULL, SW_SHOW); return 0;
        case CMD_HELP_WEB2: ShellExecuteW(NULL, L"open", URL_WEBSITE, NULL, NULL, SW_SHOW); return 0;
        case CMD_HELP_GITHUB: ShellExecuteW(NULL, L"open", URL_GITHUB, NULL, NULL, SW_SHOW); return 0;
        case CMD_HELP_STATS: showStatsDialog(); return 0;
        case CMD_HELP_PROGDIR: ShellExecuteW(NULL, L"open", g_app.exeDir, NULL, NULL, SW_SHOW); return 0;
        case CMD_HELP_CONFIG: openTextFileWithEditor(g_app.prefs); return 0;
        case CMD_HELP_ABOUT: guiShowAbout(); return 0;
        }
        break;
    }
    case WM_DROPFILES: {
        HDROP hDrop = (HDROP)wp;
        UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, NULL, 0);
        for (UINT i = 0; i < count; ++i) {
            WCHAR path[PATHBUF];
            DragQueryFileW(hDrop, i, path, PATHBUF);
            if (pathIsDirectory(path)) {
                guiBatchAddDirectory(path);
            } else if (count == 1) {
                fillFromFile(path);
            } else {
                strCopy(g_app.file, PATHBUF, path);
                addToBatch();
                if (i == 0) fillFromFile(path);
            }
        }
        DragFinish(hDrop);
        if (count > 1) {
            getBatchQueue();
            updateBatchMenu(hw);
        }
        return 0;
    }
    case WM_CLOSE:
        guiSavePosition();
        g_app.guiStartExtract = 0;
        g_app.guiMainOpen = 0;
        DestroyWindow(hw);
        return 0;
    case WM_DESTROY:
        if (g_hTip) { DestroyWindow(g_hTip); g_hTip = NULL; }
        g_hMain = NULL;
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

int createMainGui(void) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = mainWndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    wc.hbrBackground = windowBgBrush();
    wc.lpszClassName = L"UniExtractMain";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;

    ensureGuiFonts();

    /* base client size from AutoIt CreateGUI: 344 x 136, scaled for DPI */
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME;
    DWORD exStyle = WS_EX_ACCEPTFILES | WS_EX_WINDOWEDGE | (g_app.iTopmost ? WS_EX_TOPMOST : 0);
    int clientW = S(344), clientH = S(136);
    RECT rc = { 0, 0, clientW, clientH };
    AdjustWindowRectEx(&rc, style, TRUE, exStyle);
    g_minTrackW = rc.right - rc.left;
    g_minTrackH = rc.bottom - rc.top;

    g_hMain = CreateWindowExW(exStyle, L"UniExtractMain", APP_TITLE, style,
                              CW_USEDEFAULT, CW_USEDEFAULT, g_minTrackW, g_minTrackH, NULL, NULL,
                              GetModuleHandleW(NULL), NULL);
    if (!g_hMain) return 0;
    g_app.guiMainOpen = 1;
    g_app.guiStartExtract = 0;
    centerWindow(g_hMain, NULL);

    if (g_app.bOptRememberGuiSizePosition && g_app.iOptGuiWidth > 0 && g_app.iOptGuiHeight > 0) {
        SetWindowPos(g_hMain, NULL, g_app.iOptGuiPosX, g_app.iOptGuiPosY, g_app.iOptGuiWidth, g_app.iOptGuiHeight, SWP_NOZORDER);
        layoutMain(g_hMain);
    }
    if (g_app.batchQueue[0] && pathExists(g_app.batchQueue)) getBatchQueue();
    updateBatchMenu(g_hMain);

    /* prefill from command line (single file argument) or history */
    if (g_app.file[0]) {
        fillFromFile(g_app.file);
        SetWindowTextW(GetDlgItem(g_hMain, IDC_MAIN_FILE_EDIT), g_app.file);
        if (!g_app.bOptLockOutputDirectory) {
            filenameParse(g_app.file);
            SetWindowTextW(GetDlgItem(g_hMain, IDC_MAIN_DIR_EDIT), g_app.initoutdir);
        }
    }

    ShowWindow(g_hMain, SW_SHOW);
    UpdateWindow(g_hMain);
    if (g_app.file[0]) SetFocus(GetDlgItem(g_hMain, IDC_MAIN_DIR_EDIT));
    else SetFocus(GetDlgItem(g_hMain, IDC_MAIN_FILE_EDIT));
    return 1;
}

void guiSavePosition(void) {
    if (!g_hMain || !g_app.bOptRememberGuiSizePosition) return;
    RECT rc;
    if (!GetWindowRect(g_hMain, &rc)) return;
    savePrefInt(L"posx", rc.left);
    savePrefInt(L"posy", rc.top);
    savePrefInt(L"GuiWidth", rc.right - rc.left);
    savePrefInt(L"GuiHeight", rc.bottom - rc.top);
}

/* ---------------- tray icon ---------------- */
static LRESULT CALLBACK trayWndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TRAYICON) {
        if (lp == WM_LBUTTONUP) {
            if (g_hMain && IsWindow(g_hMain)) ShowWindow(g_hMain, SW_SHOW);
        } else if (lp == WM_RBUTTONUP) {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, langGet(L"EXIT_BUT"));
            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(hw);
            int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hw, NULL);
            DestroyMenu(m);
            if (cmd == 1) {
                killHelper();
                PostQuitMessage(0);
                ExitProcess(0);
            }
        }
        return 0;
    }
    if (msg == WM_DESTROY) return 0;
    return DefWindowProcW(hw, msg, wp, lp);
}

void guiCreateTray(void) {
    if (g_app.bOptNoTrayIcon) return;
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = trayWndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"UniExtractTray";
    RegisterClassW(&wc);
    HWND hw = CreateWindowExW(0, L"UniExtractTray", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, GetModuleHandleW(NULL), NULL);
    if (!hw) return;
    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hw;
    g_nid.uID = TRAY_UID;
    g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    strCopy(g_nid.szTip, COUNT_OF(g_nid.szTip), APP_TITLE);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_trayCreated = 1;
}

void guiDestroyTray(void) {
    if (g_trayCreated) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_trayCreated = 0;
    }
}

void guiUpdateTrayTooltip(const WCHAR *text) {
    if (!g_trayCreated) return;
    strCopy(g_nid.szTip, COUNT_OF(g_nid.szTip), text ? text : APP_TITLE);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

