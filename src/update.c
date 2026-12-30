/* Universal Extractor 2 - C/WinAPI port: update checker (initial port) */
#include "app.h"
#include <winhttp.h>
#include <wincrypt.h>

static int httpGet(const WCHAR *url, char **outData, DWORD *outSize) {
    *outData = NULL; *outSize = 0;
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    WCHAR host[256], path[1024];
    uc.lpszHostName = host; uc.dwHostNameLength = COUNT_OF(host);
    uc.lpszUrlPath = path; uc.dwUrlPathLength = COUNT_OF(path);
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) return 0;

    HINTERNET hSession = WinHttpOpen(L"UniExtract2/" APP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return 0;
    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 10000);
    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return 0; }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return 0; }
    BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) &&
              WinHttpReceiveResponse(hRequest, NULL);
    if (!ok) { WinHttpCloseHandle(hRequest); WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return 0; }

    DWORD cap = 4096, size = 0;
    char *buf = (char *)malloc(cap);
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
        if (size + avail + 1 > cap) { while (size + avail + 1 > cap) cap *= 2; buf = (char *)realloc(buf, cap); }
        DWORD rd = 0;
        if (!WinHttpReadData(hRequest, buf + size, avail, &rd) || rd == 0) break;
        size += rd;
        if (size > 4 * 1024 * 1024) break;
    }
    buf[size] = 0;
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    *outData = buf;
    *outSize = size;
    return 1;
}

static void md5File(const WCHAR *path, WCHAR *hexOut, size_t cap) {
    hexOut[0] = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    HCRYPTPROV prov;
    HCRYPTHASH hash;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) { CloseHandle(h); return; }
    if (!CryptCreateHash(prov, CALG_MD5, 0, 0, &hash)) { CryptReleaseContext(prov, 0); CloseHandle(h); return; }
    BYTE buf[65536];
    DWORD rd;
    while (ReadFile(h, buf, sizeof(buf), &rd, NULL) && rd > 0) CryptHashData(hash, buf, rd, 0);
    BYTE digest[16];
    DWORD dlen = sizeof(digest);
    CryptGetHashParam(hash, HP_HASHVAL, digest, &dlen, 0);
    for (int i = 0; i < 16 && (size_t)(i * 2 + 2) < cap; ++i)
        _snwprintf(hexOut + i * 2, 3, L"%02x", digest[i]);
    hexOut[32] = 0;
    CryptDestroyHash(hash);
    CryptReleaseContext(prov, 0);
    CloseHandle(h);
}

void checkUpdate(int silentMode, int checkInterval, int mode, int showProgress) {
    (void)showProgress;
    if (checkInterval) {
        /* only check once per update interval (days) */
        SYSTEMTIME now, last = { 0 };
        GetLocalTime(&now);
        swscanf_s(g_app.lastupdate, L"%hu/%hu/%hu", &last.wYear, &last.wMonth, &last.wDay);
        FILETIME ftNow, ftLast;
        SystemTimeToFileTime(&now, &ftNow);
        if (last.wYear) {
            SystemTimeToFileTime(&last, &ftLast);
            ULARGE_INTEGER a, b;
            a.LowPart = ftNow.dwLowDateTime; a.HighPart = ftNow.dwHighDateTime;
            b.LowPart = ftLast.dwLowDateTime; b.HighPart = ftLast.dwHighDateTime;
            int days = (int)((a.QuadPart - b.QuadPart) / (10000000ULL * 60 * 60 * 24));
            if (days < g_app.iOptUpdateInterval) return;
        }
    }

    Cout(L"Checking for update");
    WCHAR url[PATHBUF];
    _snwprintf(url, COUNT_OF(url), L"%sindex", g_app.sUpdateURL);
    char *index = NULL;
    DWORD size = 0;
    if (!httpGet(url, &index, &size) || !index) {
        Cout(L"Failed to get update file listing");
        if (silentMode == UPDATEMSG_PROMPT)
            guiMessage(MB_ICONWARNING, APP_NAME, langGet(L"UPDATE_FAILED"));
        return;
    }

    /* Update last check date */
    SYSTEMTIME st;
    GetLocalTime(&st);
    _snwprintf(g_app.lastupdate, COUNT_OF(g_app.lastupdate), L"%04d/%02d/%02d", st.wYear, st.wMonth, st.wDay);
    if (g_app.prefs[0]) savePref(L"lastupdate", g_app.lastupdate);

    /* Parse index lines: <path>,<size>,<md5> ; detect missing/different local files */
    int differences = 0;
    char *p = index;
    while (p && *p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = 0;
        size_t len = strlen(p);
        if (len > 0 && p[len - 1] == '\r') p[len - 1] = 0;
        /* split by commas */
        char *c1 = strchr(p, ',');
        if (c1 && p[len - 1] != '/') {
            *c1 = 0;
            char *c2 = strchr(c1 + 1, ',');
            if (c2) {
                *c2 = 0;
                long long fsize = _atoi64(c1 + 1);
                const char *md5 = c2 + 1;
                if (mode == UPDATE_ALL || mode == UPDATE_MAIN) {
                    WCHAR rel[PATHBUF];
                    MultiByteToWideChar(CP_UTF8, 0, p, -1, rel, PATHBUF);
                    for (WCHAR *q = rel; *q; ++q) if (*q == L'/') *q = L'\\';
                    WCHAR local[PATHBUF];
                    pathJoin(local, PATHBUF, g_app.exeDir, rel);
                    WIN32_FILE_ATTRIBUTE_DATA fad;
                    int diff = 1;
                    if (GetFileAttributesExW(local, GetFileExInfoStandard, &fad)) {
                        long long lsize = ((long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
                        if (lsize == fsize) {
                            WCHAR hex[64];
                            md5File(local, hex, COUNT_OF(hex));
                            char hexA[64];
                            WideCharToMultiByte(CP_ACP, 0, hex, -1, hexA, COUNT_OF(hexA), NULL, NULL);
                            if (_stricmp(hexA, md5) == 0) diff = 0;
                        }
                    }
                    if (diff) differences++;
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(index);

    if (differences > 0) {
        Cout(L"Update available: %d files differ", differences);
        if (silentMode == UPDATEMSG_PROMPT) {
            guiMessage(MB_ICONINFORMATION, APP_NAME, langGet1(L"UPDATE_PROMPT", APP_NAME));
            ShellExecuteW(NULL, L"open", URL_GITHUB L"/releases/latest", NULL, NULL, SW_SHOW);
        }
    } else {
        Cout(L"No updates found");
        if (silentMode == UPDATEMSG_PROMPT)
            guiMessage(MB_ICONINFORMATION, APP_NAME, langGet1(L"UPDATE_CURRENT", APP_NAME));
    }
}

void afterUpdate(void) {
    Cout(L"Running post-update tasks");
    /* Remove leftover temporary files from updater */
    WCHAR tmp[PATHBUF];
    pathJoin(tmp, PATHBUF, g_app.exeDir, L"UniExtract.exe.old");
    if (pathExists(tmp)) DeleteFileW(tmp);
}

