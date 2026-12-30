/* Universal Extractor 2 - C/WinAPI port: utility helpers */
#include "common.h"
#include <wincrypt.h>
#include <shlobj.h>

/* ---------------- StrBuf ---------------- */
void sbInit(StrBuf *sb) { sb->buf = NULL; sb->len = 0; sb->cap = 0; }

void sbFree(StrBuf *sb) { free(sb->buf); sb->buf = NULL; sb->len = 0; sb->cap = 0; }

void sbClear(StrBuf *sb) { sb->len = 0; if (sb->buf) sb->buf[0] = 0; }

void sbReserve(StrBuf *sb, size_t extra) {
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap) return;
    size_t cap = sb->cap ? sb->cap * 2 : 256;
    while (cap < need) cap *= 2;
    WCHAR *nb = (WCHAR *)realloc(sb->buf, cap * sizeof(WCHAR));
    if (!nb) return;
    sb->buf = nb;
    sb->cap = cap;
    if (sb->len == 0) sb->buf[0] = 0;
}

void sbAppendN(StrBuf *sb, const WCHAR *s, size_t n) {
    if (!s || !n) return;
    sbReserve(sb, n);
    if (!sb->buf) return;
    memcpy(sb->buf + sb->len, s, n * sizeof(WCHAR));
    sb->len += n;
    sb->buf[sb->len] = 0;
}

void sbAppend(StrBuf *sb, const WCHAR *s) { if (s) sbAppendN(sb, s, wcslen(s)); }

void sbAppendChar(StrBuf *sb, WCHAR c) { sbAppendN(sb, &c, 1); }

void sbAppendFmt(StrBuf *sb, const WCHAR *fmt, ...) {
    WCHAR stackbuf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnwprintf(stackbuf, COUNT_OF(stackbuf) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) {
        /* might be longer than stackbuf: use dynamic buffer */
        WCHAR *dyn = (WCHAR *)malloc(32768 * sizeof(WCHAR));
        if (!dyn) return;
        va_start(ap, fmt);
        _vsnwprintf(dyn, 32767, fmt, ap);
        va_end(ap);
        dyn[32767] = 0;
        sbAppend(sb, dyn);
        free(dyn);
        return;
    }
    stackbuf[COUNT_OF(stackbuf) - 1] = 0;
    sbAppendN(sb, stackbuf, (size_t)n);
}

const WCHAR *sbStr(StrBuf *sb) { return sb->buf ? sb->buf : L""; }

WCHAR *sbDetach(StrBuf *sb) {
    WCHAR *p = sb->buf;
    if (!p) { p = (WCHAR *)calloc(1, sizeof(WCHAR)); }
    sb->buf = NULL; sb->len = sb->cap = 0;
    return p;
}

/* ---------------- String helpers ---------------- */
int strEqI(const WCHAR *a, const WCHAR *b) {
    if (!a || !b) return a == b;
    return _wcsicmp(a, b) == 0;
}

int strStartsWithI(const WCHAR *s, const WCHAR *prefix) {
    if (!s || !prefix) return 0;
    size_t n = wcslen(prefix);
    return _wcsnicmp(s, prefix, n) == 0;
}

int strStartsWith(const WCHAR *s, const WCHAR *prefix) {
    if (!s || !prefix) return 0;
    return wcsncmp(s, prefix, wcslen(prefix)) == 0;
}

int strContains(const WCHAR *s, const WCHAR *needle) {
    if (!s || !needle) return 0;
    return wcsstr(s, needle) != NULL;
}

int strContainsI(const WCHAR *s, const WCHAR *needle) {
    if (!s || !needle) return 0;
    size_t nl = wcslen(needle);
    if (nl == 0) return 1;
    for (const WCHAR *p = s; *p; ++p) {
        if (_wcsnicmp(p, needle, nl) == 0) return 1;
    }
    return 0;
}

const WCHAR *strLastChar(const WCHAR *s, WCHAR c) {
    const WCHAR *last = NULL;
    if (!s) return NULL;
    for (const WCHAR *p = s; *p; ++p) if (*p == c) last = p;
    return last;
}

void strCopy(WCHAR *dst, size_t cap, const WCHAR *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = 0; return; }
    wcsncpy(dst, src, cap - 1);
    dst[cap - 1] = 0;
}

void strCat(WCHAR *dst, size_t cap, const WCHAR *src) {
    if (!dst || cap == 0 || !src) return;
    size_t l = wcslen(dst);
    if (l >= cap - 1) return;
    wcsncpy(dst + l, src, cap - l - 1);
    dst[cap - 1] = 0;
}

void strTrimRight(WCHAR *s) {
    if (!s) return;
    size_t l = wcslen(s);
    while (l > 0 && iswspace(s[l - 1])) s[--l] = 0;
}

void strTrimLeft(WCHAR *s) {
    if (!s) return;
    WCHAR *p = s;
    while (*p && iswspace(*p)) ++p;
    if (p != s) memmove(s, p, (wcslen(p) + 1) * sizeof(WCHAR));
}

void strTrim(WCHAR *s) { strTrimLeft(s); strTrimRight(s); }

int strToIntDef(const WCHAR *s, int def) {
    if (!s || !*s) return def;
    WCHAR *end = NULL;
    long v = wcstol(s, &end, 10);
    if (end == s) return def;
    return (int)v;
}

/* ---------------- Path helpers ---------------- */
void pathDirName(const WCHAR *path, WCHAR *out, size_t cap) {
    const WCHAR *slash = strLastChar(path, L'\\');
    if (!slash) slash = strLastChar(path, L'/');
    if (!slash) { strCopy(out, cap, L""); return; }
    size_t n = (size_t)(slash - path);
    if (n >= cap) n = cap - 1;
    memcpy(out, path, n * sizeof(WCHAR));
    out[n] = 0;
    /* keep drive root like "C:" -> "C:\" handled by callers */
}

const WCHAR *pathFileName(const WCHAR *path) {
    const WCHAR *slash = strLastChar(path, L'\\');
    const WCHAR *slash2 = strLastChar(path, L'/');
    if (slash2 && (!slash || slash2 > slash)) slash = slash2;
    return slash ? slash + 1 : path;
}

void pathJoin(WCHAR *out, size_t cap, const WCHAR *a, const WCHAR *b) {
    strCopy(out, cap, a);
    pathAppendSep(out, cap);
    while (*b == L'\\' || *b == L'/') ++b;
    strCat(out, cap, b);
}

void pathAppendSep(WCHAR *path, size_t cap) {
    size_t l = wcslen(path);
    if (l == 0 || l >= cap - 1) return;
    if (path[l - 1] != L'\\') { path[l] = L'\\'; path[l + 1] = 0; }
}

void pathRemoveTrailingSep(WCHAR *path) {
    size_t l = wcslen(path);
    while (l > 1 && (path[l - 1] == L'\\' || path[l - 1] == L'/')) path[--l] = 0;
    /* keep "C:\" root intact */
    if (l == 3 && path[1] == L':' && (path[2] == L'\\')) return;
}

void pathFull(const WCHAR *path, WCHAR *out, size_t cap) {
    WCHAR tmp[PATHBUF];
    if (!path || !*path) { strCopy(out, cap, L""); return; }
    DWORD n = GetFullPathNameW(path, PATHBUF, tmp, NULL);
    if (n == 0 || n >= PATHBUF) { strCopy(out, cap, path); return; }
    strCopy(out, cap, tmp);
}

void pathCombine(WCHAR *out, size_t cap, const WCHAR *dir, const WCHAR *name) {
    pathJoin(out, cap, dir, name);
}

int pathExists(const WCHAR *path) {
    if (!path || !*path) return 0;
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES;
}

int pathIsDirectory(const WCHAR *path) {
    if (!path || !*path) return 0;
    size_t l = wcslen(path);
    if (l && path[l - 1] == L'*') return 0;
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

int pathIsRelative(const WCHAR *path) {
    if (!path || !*path) return 1;
    if (path[0] == L'\\' || path[0] == L'/') return 0;
    if (iswalpha(path[0]) && path[1] == L':') return 0;
    return 1;
}

int pathIsUNC(const WCHAR *path) {
    return path && path[0] == L'\\' && path[1] == L'\\';
}

unsigned int rngNext(void) {
    static unsigned int state = 0;
    if (state == 0) rngSeed();
    state = state * 1103515245u + 12345u;
    return (state >> 16) & 0x7fff;
}

void rngSeed(void) {
    static int seeded = 0;
    if (seeded) return;
    seeded = 1;
    LARGE_INTEGER li;
    QueryPerformanceCounter(&li);
    srand((unsigned int)(GetTickCount() ^ li.LowPart ^ (GetCurrentProcessId() << 16)));
}

void randomName(WCHAR *out, int len, int lowerOnly) {
    int i;
    int lo = lowerOnly ? 97 : 97;
    int hi = lowerOnly ? 122 : 122;
    (void)lo; (void)hi;
    for (i = 0; i < len; ++i) out[i] = (WCHAR)(L'a' + (rand() % 26));
    out[len] = 0;
}

void pathTempFile(const WCHAR *dir, const WCHAR *prefix, const WCHAR *ext, WCHAR *out, size_t cap) {
    WCHAR name[64];
    for (int tries = 0; tries < 100; ++tries) {
        WCHAR rnd[16];
        randomName(rnd, 6, 0);
        _snwprintf(name, COUNT_OF(name), L"%s%s%s", prefix ? prefix : L"", rnd, ext ? ext : L"");
        pathJoin(out, cap, dir, name);
        if (!pathExists(out)) return;
    }
}

int ensureDir(const WCHAR *path) {
    if (!path || !*path) return 0;
    if (pathIsDirectory(path)) return 1;
    WCHAR tmp[PATHBUF];
    strCopy(tmp, PATHBUF, path);
    pathRemoveTrailingSep(tmp);
    /* create intermediate directories */
    for (WCHAR *p = tmp + 1; *p; ++p) {
        if (*p == L'\\' || *p == L'/') {
            WCHAR saved = *p;
            *p = 0;
            if (wcslen(tmp) > 0 && !(wcslen(tmp) == 2 && tmp[1] == L':')) CreateDirectoryW(tmp, NULL);
            *p = saved;
        }
    }
    return CreateDirectoryW(tmp, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

int ensureParentDir(const WCHAR *path) {
    WCHAR dir[PATHBUF];
    pathDirName(path, dir, PATHBUF);
    if (dir[0] == 0) return 0;
    if (wcslen(dir) == 2 && dir[1] == L':') { dir[2] = L'\\'; dir[3] = 0; }
    return ensureDir(dir);
}

/* ---------------- INI helpers ---------------- */
void iniRead(const WCHAR *file, const WCHAR *section, const WCHAR *key, const WCHAR *def, WCHAR *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = 0;
    GetPrivateProfileStringW(section, key, def ? def : L"", out, (DWORD)cap, file);
    /* Strip surrounding quotes the way AutoIt's IniRead does for string values */
    size_t l = wcslen(out);
    if (l >= 2 && out[0] == L'"' && out[l - 1] == L'"') {
        memmove(out, out + 1, (l - 1) * sizeof(WCHAR));
        out[l - 2] = 0;
    }
}

int iniReadInt(const WCHAR *file, const WCHAR *section, const WCHAR *key, int def) {
    WCHAR buf[128];
    GetPrivateProfileStringW(section, key, L"", buf, COUNT_OF(buf), file);
    if (!buf[0]) return def;
    WCHAR *end = NULL;
    long v = wcstol(buf, &end, 10);
    if (end == buf) return def;
    return (int)v;
}

int iniWrite(const WCHAR *file, const WCHAR *section, const WCHAR *key, const WCHAR *value) {
    /* Make sure new files are UTF-16LE like the AutoIt version expects */
    if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES) {
        ensureParentDir(file);
        HANDLE h = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            WORD bom = 0xFEFF;
            DWORD wr = 0;
            WriteFile(h, &bom, sizeof(bom), &wr, NULL);
            CloseHandle(h);
        }
    }
    return WritePrivateProfileStringW(section, key, value, file) != 0;
}

int iniWriteInt(const WCHAR *file, const WCHAR *section, const WCHAR *key, int value) {
    WCHAR buf[32];
    _snwprintf(buf, COUNT_OF(buf), L"%d", value);
    return iniWrite(file, section, key, buf);
}

int iniDeleteKey(const WCHAR *file, const WCHAR *section, const WCHAR *key) {
    return WritePrivateProfileStringW(section, key, NULL, file) != 0;
}

int iniDeleteSection(const WCHAR *file, const WCHAR *section) {
    return WritePrivateProfileStringW(section, NULL, NULL, file) != 0;
}

int iniReadSection(const WCHAR *file, const WCHAR *section, WCHAR ***keys, WCHAR ***vals, int *count) {
    *keys = NULL; *vals = NULL; *count = 0;
    DWORD bytes = 4096;
    WCHAR *buf = NULL;
    DWORD copied;
    for (int tries = 0; tries < 12; ++tries) {
        WCHAR *nb = (WCHAR *)realloc(buf, bytes * sizeof(WCHAR));
        if (!nb) { free(buf); return 0; }
        buf = nb;
        copied = GetPrivateProfileSectionW(section, buf, bytes, file);
        if (copied < bytes - 2) break;
        bytes *= 2;
    }
    if (copied == 0) { free(buf); return 0; }

    int cap = 8, n = 0;
    WCHAR **k = (WCHAR **)calloc(cap, sizeof(WCHAR *));
    WCHAR **v = (WCHAR **)calloc(cap, sizeof(WCHAR *));
    if (!k || !v) { free(k); free(v); free(buf); return 0; }

    WCHAR *p = buf;
    while (*p) {
        size_t l = wcslen(p);
        WCHAR *eq = wcschr(p, L'=');
        if (n >= cap) {
            cap *= 2;
            k = (WCHAR **)realloc(k, cap * sizeof(WCHAR *));
            v = (WCHAR **)realloc(v, cap * sizeof(WCHAR *));
        }
        if (eq) {
            size_t kl = (size_t)(eq - p);
            k[n] = (WCHAR *)malloc((kl + 1) * sizeof(WCHAR));
            memcpy(k[n], p, kl * sizeof(WCHAR));
            k[n][kl] = 0;
            strTrim(k[n]);
            size_t vl = wcslen(eq + 1);
            v[n] = (WCHAR *)malloc((vl + 1) * sizeof(WCHAR));
            memcpy(v[n], eq + 1, (vl + 1) * sizeof(WCHAR));
            strTrim(v[n]);
            /* strip quotes */
            size_t vl2 = wcslen(v[n]);
            if (vl2 >= 2 && v[n][0] == L'"' && v[n][vl2 - 1] == L'"') {
                memmove(v[n], v[n] + 1, (vl2 - 1) * sizeof(WCHAR));
                v[n][vl2 - 2] = 0;
            }
            n++;
        }
        p += l + 1;
    }
    free(buf);
    *keys = k; *vals = v; *count = n;
    return n;
}

void iniFreeSection(WCHAR **keys, WCHAR **vals, int count) {
    if (keys) { for (int i = 0; i < count; ++i) free(keys[i]); free(keys); }
    if (vals) { for (int i = 0; i < count; ++i) free(vals[i]); free(vals); }
}

/* ---------------- Registry helpers ---------------- */
static int regOpenKey(HKEY root, const WCHAR *subkey, REGSAM sam, HKEY *out) {
    return RegOpenKeyExW(root, subkey, 0, sam, out) == ERROR_SUCCESS;
}

int regReadStr(HKEY root, const WCHAR *subkey, const WCHAR *name, WCHAR *out, size_t cap) {
    HKEY h;
    out[0] = 0;
    if (!regOpenKey(root, subkey, KEY_READ, &h)) return 0;
    DWORD type = 0, bytes = (DWORD)(cap * sizeof(WCHAR));
    LONG r = RegQueryValueExW(h, name, NULL, &type, (BYTE *)out, &bytes);
    RegCloseKey(h);
    if (r != ERROR_SUCCESS) { out[0] = 0; return 0; }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        if (type == REG_DWORD && bytes >= 4) {
            DWORD v; memcpy(&v, out, 4);
            _snwprintf(out, cap, L"%u", v);
            return 1;
        }
        out[0] = 0; return 0;
    }
    out[cap - 1] = 0;
    return 1;
}

int regReadDword(HKEY root, const WCHAR *subkey, const WCHAR *name, DWORD *out) {
    HKEY h;
    if (!regOpenKey(root, subkey, KEY_READ, &h)) return 0;
    DWORD type = 0, val = 0, bytes = sizeof(val);
    LONG r = RegQueryValueExW(h, name, NULL, &type, (BYTE *)&val, &bytes);
    RegCloseKey(h);
    if (r != ERROR_SUCCESS || type != REG_DWORD) return 0;
    *out = val;
    return 1;
}

int regWriteDword(HKEY root, const WCHAR *subkey, const WCHAR *name, DWORD val) {
    HKEY h;
    if (RegCreateKeyExW(root, subkey, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL) != ERROR_SUCCESS) return 0;
    LONG r = RegSetValueExW(h, name, 0, REG_DWORD, (const BYTE *)&val, sizeof(val));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}

int regWriteStr(HKEY root, const WCHAR *subkey, const WCHAR *name, const WCHAR *val) {
    HKEY h;
    if (RegCreateKeyExW(root, subkey, 0, NULL, 0, KEY_WRITE, NULL, &h, NULL) != ERROR_SUCCESS) return 0;
    LONG r = RegSetValueExW(h, name, 0, REG_SZ, (const BYTE *)val,
                            (DWORD)((wcslen(val) + 1) * sizeof(WCHAR)));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}

int regKeyExists(HKEY root, const WCHAR *subkey) {
    HKEY h;
    if (!regOpenKey(root, subkey, KEY_READ, &h)) return 0;
    RegCloseKey(h);
    return 1;
}

int regDeleteKeyTree(HKEY root, const WCHAR *subkey) {
    return RegDeleteTreeW(root, subkey) == ERROR_SUCCESS;
}

/* ---------------- File helpers ---------------- */
WCHAR *readFileAll(const WCHAR *path, size_t *sizeOut) {
    if (sizeOut) *sizeOut = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz)) { CloseHandle(h); return NULL; }
    if (sz.QuadPart > 256LL * 1024 * 1024) { CloseHandle(h); return NULL; }
    size_t len = (size_t)sz.QuadPart;
    WCHAR *buf = (WCHAR *)malloc((len + 2) * sizeof(WCHAR));
    if (!buf) { CloseHandle(h); return NULL; }
    DWORD rd = 0;
    ReadFile(h, buf, (DWORD)len, &rd, NULL);
    CloseHandle(h);
    buf[rd / sizeof(WCHAR)] = 0;
    if (sizeOut) *sizeOut = rd;
    return buf;
}

WCHAR *readTextFileW(const WCHAR *path) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz)) { CloseHandle(h); return NULL; }
    if (sz.QuadPart > 64LL * 1024 * 1024) { CloseHandle(h); return NULL; }
    size_t len = (size_t)sz.QuadPart;
    BYTE *raw = (BYTE *)malloc(len + 4);
    if (!raw) { CloseHandle(h); return NULL; }
    DWORD rd = 0;
    ReadFile(h, raw, (DWORD)len, &rd, NULL);
    CloseHandle(h);
    raw[rd] = 0; raw[rd + 1] = 0;

    WCHAR *out = NULL;
    if (rd >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
        size_t chars = (rd - 2) / 2;
        out = (WCHAR *)malloc((chars + 1) * sizeof(WCHAR));
        if (out) { memcpy(out, raw + 2, chars * sizeof(WCHAR)); out[chars] = 0; }
    } else if (rd >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
        size_t chars = (rd - 2) / 2;
        out = (WCHAR *)malloc((chars + 1) * sizeof(WCHAR));
        if (out) {
            for (size_t i = 0; i < chars; ++i)
                out[i] = (WCHAR)((raw[2 + i * 2] << 8) | raw[3 + i * 2]);
            out[chars] = 0;
        }
    } else {
        const BYTE *start = raw;
        DWORD startLen = rd;
        if (rd >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) { start += 3; startLen -= 3; }
        int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char *)start, (int)startLen, NULL, 0);
        if (wlen <= 0) wlen = MultiByteToWideChar(CP_ACP, 0, (const char *)start, (int)startLen, NULL, 0);
        out = (WCHAR *)malloc((size_t)(wlen + 1) * sizeof(WCHAR));
        if (out) {
            int got = MultiByteToWideChar(CP_UTF8, 0, (const char *)start, (int)startLen, out, wlen);
            if (got <= 0) got = MultiByteToWideChar(CP_ACP, 0, (const char *)start, (int)startLen, out, wlen);
            if (got < 0) got = 0;
            out[got] = 0;
        }
    }
    free(raw);
    return out;
}

int writeFileAll(const WCHAR *path, const WCHAR *data, size_t bytes) {
    ensureParentDir(path);
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD wr = 0;
    BOOL ok = WriteFile(h, data, (DWORD)bytes, &wr, NULL);
    CloseHandle(h);
    return ok && wr == bytes;
}

int fileDeleteRetry(const WCHAR *path, int sleepMs) {
    if (!pathExists(path)) return 0;
    if (pathIsDirectory(path)) return 0;
    Cout(L"Deleting file %s", path);
    if (DeleteFileW(path)) return 1;
    Cout(L"Failed to delete file \"%s\", retrying", path);
    if (sleepMs > 0) Sleep(sleepMs);
    if (DeleteFileW(path)) return 1;
    Cout(L"Failed again, error %lu", GetLastError());
    return 0;
}

static void dirSizeRec(const WCHAR *path, __int64 *total) {
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, path, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        WCHAR full[PATHBUF];
        pathJoin(full, PATHBUF, path, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            dirSizeRec(full, total);
        } else {
            *total += ((__int64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int dirGetSize(const WCHAR *path, __int64 *sizeOut) {
    *sizeOut = 0;
    if (!pathIsDirectory(path)) return 0;
    dirSizeRec(path, sizeOut);
    return 1;
}

int dirRemoveRecursive(const WCHAR *path) {
    if (!pathIsDirectory(path)) return 0;
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, path, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            WCHAR full[PATHBUF];
            pathJoin(full, PATHBUF, path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                dirRemoveRecursive(full);
            } else {
                SetFileAttributesW(full, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(full);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryW(path) != 0;
}

int fileMoveEx(const WCHAR *src, const WCHAR *dst, int flags) {
    DWORD f = MOVEFILE_COPY_ALLOWED;
    if (flags & 1) f |= MOVEFILE_REPLACE_EXISTING;
    if (flags & 8) f |= MOVEFILE_WRITE_THROUGH;
    return MoveFileExW(src, dst, f) != 0;
}

int dirMoveEx(const WCHAR *src, const WCHAR *dst, int flags) {
    /* MoveFileEx works for directories on the same volume; fall back to copy */
    DWORD f = MOVEFILE_COPY_ALLOWED;
    if (flags & 1) f |= MOVEFILE_REPLACE_EXISTING;
    if (MoveFileExW(src, dst, f)) return 1;
    /* try creating destination and moving children */
    if (!ensureDir(dst)) return 0;
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, src, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        WCHAR s[PATHBUF], d[PATHBUF];
        pathJoin(s, PATHBUF, src, fd.cFileName);
        pathJoin(d, PATHBUF, dst, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!dirMoveEx(s, d, flags)) ok = 0;
        } else {
            if (pathExists(d) && !(flags & 1)) { ok = 0; continue; }
            if (!fileMoveEx(s, d, flags)) ok = 0;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (ok) RemoveDirectoryW(src);
    return ok;
}

int fileCopyEx(const WCHAR *src, const WCHAR *dst, int failIfExists) {
    ensureParentDir(dst);
    return CopyFileW(src, dst, failIfExists ? TRUE : FALSE) != 0;
}

int hasWriteAccess(const WCHAR *path, int bDelete) {
    Cout(L"Testing write access");
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        Cout(L"Access denied");
        return 0;
    }
    CloseHandle(h);
    if (bDelete) DeleteFileW(path);
    return 1;
}

int canAccess(const WCHAR *path) {
    Cout(L"Checking permissions for path %s", path);
    int exists = pathExists(path);
    size_t l = wcslen(path);
    if (pathIsDirectory(path) || (!exists && l && path[l - 1] == L'\\')) {
        WCHAR tmp[PATHBUF];
        pathTempFile(path, L"", L"", tmp, PATHBUF);
        return hasWriteAccess(tmp, 1);
    }
    return exists;
}

int driveFreeMB(const WCHAR *path, double *freeMB) {
    WCHAR root[4] = { 0 };
    if (path && path[0] && path[1] == L':') { root[0] = path[0]; root[1] = L':'; root[2] = L'\\'; }
    else {
        WCHAR full[PATHBUF];
        pathFull(path, full, PATHBUF);
        if (full[0] && full[1] == L':') { root[0] = full[0]; root[1] = L':'; root[2] = L'\\'; }
        else { strCopy(root, 4, L"\\"); }
    }
    ULARGE_INTEGER avail, total, freeb;
    if (!GetDiskFreeSpaceExW(root, &avail, &total, &freeb)) { *freeMB = 0; return 0; }
    *freeMB = (double)avail.QuadPart / (1024.0 * 1024.0);
    return 1;
}

int getFileTimeWrite(const WCHAR *path, FILETIME *ft) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return 0;
    *ft = data.ftLastWriteTime;
    return 1;
}

int fileGetSizeMB(const WCHAR *path, double *mb) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return 0;
    __int64 sz = ((__int64)data.nFileSizeHigh << 32) | data.nFileSizeLow;
    *mb = (double)sz / (1024.0 * 1024.0);
    return 1;
}

/* ---------------- Misc ---------------- */
void formatDateTime(WCHAR *out, size_t cap, int withMs) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (withMs)
        _snwprintf(out, cap, L"%04d-%02d-%02d %02d:%02d:%02d:%03d", st.wYear, st.wMonth, st.wDay,
                   st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    else
        _snwprintf(out, cap, L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay,
                   st.wHour, st.wMinute, st.wSecond);
}

const WCHAR *osLanguageName(void) {
    static const WCHAR *langIds[] = {
        L"0409 0809 0c09 1009 1409 1809 1c09 2009 2409 2809 2c09 3009 3409", L"0804 0c04 1004", L"0406",
        L"0413 0813", L"0425", L"040b", L"040c 080c 0c0c 100c 140c 180c", L"0407 0807 0c07 1007 1407", L"040e", L"0410 0810",
        L"0411", L"0414 0814", L"0415", L"0816", L"0418", L"0419", L"081a 0c1a",
        L"040a 080a 0c0a 100a 140a 180a 1c0a 200a 240a 280a 2c0a 300a 340a 380a 3c0a 400a 440a 480a 4c0a 500a", L"041d 081d",
        L"0401 0801 0c01 1001 1401 1801 1c01 2001 2401 2801 3001 3401 3801 3c01 4001", L"042b", L"0402", L"041a", L"0405", L"0408",
        L"0412", L"0429", L"0416", L"041b", L"0404", L"041e", L"041f", L"0422", L"0403", L"042a"
    };
    static const WCHAR *languages[] = {
        L"English", L"Chinese (Simplified)", L"Danish", L"Dutch", L"Estonian", L"Finnish", L"French", L"German", L"Hungarian", L"Italian",
        L"Japanese", L"Norwegian", L"Polish", L"Portuguese", L"Romanian", L"Russian", L"Serbian", L"Spanish", L"Swedish", L"Arabic", L"Armenian",
        L"Bulgarian", L"Croatian", L"Czech", L"Greek", L"Korean", L"Farsi", L"Portuguese (Brazilian)", L"Slovak", L"Taiwanese", L"Thai", L"Turkish",
        L"Ukrainian", L"Catalan", L"Vietnamese"
    };
    WCHAR lang[16];
    _snwprintf(lang, COUNT_OF(lang), L"%04x", (unsigned)GetUserDefaultUILanguage());
    for (size_t i = 0; i < COUNT_OF(langIds); ++i) {
        if (strContainsI(langIds[i], lang)) {
            Cout(L"Selecting language based on OS language: %s", languages[i]);
            return languages[i];
        }
    }
    return languages[1];
}

int isWin10OrNewer(void) {
    typedef LONG (WINAPI *RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        RtlGetVersionFn fn = (RtlGetVersionFn)(void *)GetProcAddress(ntdll, "RtlGetVersion");
        if (fn) {
            RTL_OSVERSIONINFOW vi;
            vi.dwOSVersionInfoSize = sizeof(vi);
            if (fn(&vi) == 0) return vi.dwMajorVersion >= 10;
        }
    }
    return 0;
}

int isWin7OrNewer(void) {
    typedef LONG (WINAPI *RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        RtlGetVersionFn fn = (RtlGetVersionFn)(void *)GetProcAddress(ntdll, "RtlGetVersion");
        if (fn) {
            RTL_OSVERSIONINFOW vi;
            vi.dwOSVersionInfoSize = sizeof(vi);
            if (fn(&vi) == 0) return vi.dwMajorVersion > 6 || (vi.dwMajorVersion == 6 && vi.dwMinorVersion >= 1);
        }
    }
    return 1;
}

int isWinXP(void) { return 0; }

int isAdmin(void) {
    BOOL admin = FALSE;
    PSID grp = NULL;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                                 0, 0, 0, 0, 0, 0, &grp)) {
        CheckTokenMembership(NULL, grp, &admin);
        FreeSid(grp);
    }
    return admin ? 1 : 0;
}

void getAppPath(WCHAR *out, size_t cap) {
    GetModuleFileNameW(NULL, out, (DWORD)cap);
}

void envParse(const WCHAR *in, WCHAR *out, size_t cap) {
    DWORD n = ExpandEnvironmentStringsW(in, out, (DWORD)cap);
    if (n == 0 || n > cap) strCopy(out, cap, in);
}

void quoteString(const WCHAR *in, WCHAR *out, size_t cap, int bDouble) {
    const WCHAR *q = bDouble ? L"\"\"" : L"\"";
    strCopy(out, cap, q);
    strCat(out, cap, in);
    strCat(out, cap, L"\"");
}

void base64DecodeUtf16(const WCHAR *input, WCHAR *out, size_t cap) {
    out[0] = 0;
    if (!input || !*input) return;
    DWORD needed = 0;
    if (!CryptStringToBinaryW(input, 0, CRYPT_STRING_BASE64, NULL, &needed, NULL, NULL)) return;
    if (needed == 0) return;
    BYTE *bin = (BYTE *)malloc(needed + 2);
    if (!bin) return;
    memset(bin, 0, needed + 2);
    if (!CryptStringToBinaryW(input, 0, CRYPT_STRING_BASE64, bin, &needed, NULL, NULL)) { free(bin); return; }
    /* UTF-16LE -> wide string */
    size_t chars = needed / 2;
    if (chars >= cap) chars = cap - 1;
    memcpy(out, bin, chars * sizeof(WCHAR));
    out[chars] = 0;
    free(bin);
}

int wildcardMatch(const WCHAR *pattern, const WCHAR *name) {
    return PathMatchSpecW(name, pattern) ? 1 : 0;
}

