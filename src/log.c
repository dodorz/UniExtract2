/* Universal Extractor 2 - C/WinAPI port: logging, warnings, log evaluation */
#include "app.h"

static StrBuf g_log;
static int g_logInited = 0;

void logInit(void) {
    if (g_logInited) return;
    sbInit(&g_log);
    g_logInited = 1;
}

const WCHAR *logGetFull(void) {
    logInit();
    return sbStr(&g_log);
}

const WCHAR *getDateTimeStr(void) {
    static WCHAR buf[64];
    formatDateTime(buf, COUNT_OF(buf), 0);
    return buf;
}

void Cout(const WCHAR *fmt, ...) {
    logInit();
    WCHAR msg[8192];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(msg, COUNT_OF(msg) - 1, fmt, ap);
    va_end(ap);
    msg[COUNT_OF(msg) - 1] = 0;

    WCHAR ts[64];
    formatDateTime(ts, COUNT_OF(ts), 1);
    sbAppendFmt(&g_log, L"%s\t%s\r\n", ts, msg);

    /* optional debug log file for troubleshooting (set UE_DEBUG=1) */
    static int debugChecked = 0, debugOn = 0;
    if (!debugChecked) {
        debugChecked = 1;
        WCHAR v[8];
        debugOn = GetEnvironmentVariableW(L"UE_DEBUG", v, COUNT_OF(v)) > 0;
    }
    if (debugOn) {
        WCHAR path[PATHBUF], line[8192];
        GetTempPathW(PATHBUF, path);
        strCat(path, PATHBUF, L"ue_debug.log");
        _snwprintf(line, COUNT_OF(line), L"%s\t%s\r\n", ts, msg);
        HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            LARGE_INTEGER sz;
            GetFileSizeEx(h, &sz);
            if (sz.QuadPart == 0) { WORD bom = 0xFEFF; WriteFile(h, &bom, 2, &wr, NULL); }
            WriteFile(h, line, (DWORD)(wcslen(line) * sizeof(WCHAR)), &wr, NULL);
            CloseHandle(h);
        }
    }

    if (g_log.buf) {
        /* also write to an attached console when running from a terminal */
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (hOut && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) == FILE_TYPE_CHAR) {
            DWORD wr;
            WriteConsoleW(hOut, msg, (DWORD)wcslen(msg), &wr, NULL);
            WriteConsoleW(hOut, L"\r\n", 2, &wr, NULL);
        }
    }
}

void addWarning(const WCHAR *msg) {
    if (!msg || !*msg) return;
    if (g_app.warningCount >= g_app.warningCap) {
        int nc = g_app.warningCap ? g_app.warningCap * 2 : 8;
        WCHAR **nw = (WCHAR **)realloc(g_app.warnings, nc * sizeof(WCHAR *));
        if (!nw) return;
        g_app.warnings = nw;
        g_app.warningCap = nc;
    }
    g_app.warnings[g_app.warningCount++] = _wcsdup(msg);
}

int warningCount(void) { return g_app.warningCount; }

const WCHAR *warningGet(int i) {
    if (i < 0 || i >= g_app.warningCount) return L"";
    return g_app.warnings[i];
}

void saveLog(const WCHAR *status, WCHAR *outPath, size_t cap) {
    logInit();
    SYSTEMTIME st;
    GetLocalTime(&st);
    WCHAR name[PATHBUF];
    WCHAR fileName[256];
    if (g_app.file[0]) {
        _snwprintf(fileName, COUNT_OF(fileName), L"_%s.%s", getFileName(), g_app.fileext);
    } else {
        fileName[0] = 0;
    }
    WCHAR statusPart[128];
    if (status && *status && !strEqI(status, USTATUS_SUCCESS))
        _snwprintf(statusPart, COUNT_OF(statusPart), L"_%s", status);
    else
        statusPart[0] = 0;

    _snwprintf(name, PATHBUF, L"%s%04d-%02d-%02d_%02d-%02d-%02d%s%s.log",
               g_app.logdir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
               statusPart, fileName);

    /* write as UTF-16LE with BOM */
    ensureDir(g_app.logdir);
    HANDLE h = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        WORD bom = 0xFEFF;
        DWORD wr = 0;
        WriteFile(h, &bom, sizeof(bom), &wr, NULL);
        const WCHAR *log = sbStr(&g_log);
        WriteFile(h, log, (DWORD)(wcslen(log) * sizeof(WCHAR)), &wr, NULL);
        CloseHandle(h);
    }
    if (outPath && cap) strCopy(outPath, cap, name);
    Cout(L"Saved log file %s", name);
}

