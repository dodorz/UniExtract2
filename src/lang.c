/* Universal Extractor 2 - C/WinAPI port: translations */
#include "app.h"

#define LANG_RING 16
static WCHAR langRing[LANG_RING][8192];
static int langRingIdx = 0;

static WCHAR *langNextBuf(void) {
    WCHAR *b = langRing[langRingIdx];
    langRingIdx = (langRingIdx + 1) % LANG_RING;
    b[0] = 0;
    return b;
}

static void replaceAllInPlace(WCHAR *buf, size_t cap, const WCHAR *find, const WCHAR *repl) {
    size_t fl = wcslen(find);
    size_t rl = wcslen(repl);
    if (fl == 0) return;
    WCHAR *p = buf;
    while ((p = wcsstr(p, find)) != NULL) {
        size_t tail = wcslen(p + fl);
        if ((size_t)(p - buf) + rl + tail + 1 > cap) break;
        memmove(p + rl, p + fl, (tail + 1) * sizeof(WCHAR));
        memcpy(p, repl, rl * sizeof(WCHAR));
        p += rl;
    }
}

int hasTranslation(const WCHAR *language) {
    if (!language || !*language) return 0;
    if (strEqI(language, L"English")) return 1;
    WCHAR path[PATHBUF];
    _snwprintf(path, PATHBUF, L"%s\\%s.ini", g_app.langdir, language);
    return pathExists(path);
}

const WCHAR *langTranslate(const WCHAR *key, const WCHAR *def) {
    WCHAR *out = langNextBuf();
    WCHAR path[PATHBUF];

    if (g_app.language[0] && !strEqI(g_app.language, L"English")) {
        _snwprintf(path, PATHBUF, L"%s\\%s.ini", g_app.langdir, g_app.language);
        iniRead(path, L"UniExtract", key, L"", out, 8192);
    } else {
        iniRead(g_app.sEnglishLangFile, L"UniExtract", key, L"", out, 8192);
    }
    if (!out[0]) {
        Cout(L"Translation not found for term %s", key);
        iniRead(g_app.sEnglishLangFile, L"UniExtract", key, L"", out, 8192);
        if (!out[0]) {
            Cout(L"Warning: term %s is not defined", key);
            strCopy(out, 8192, def ? def : key);
            return out;
        }
    }
    if (wcschr(out, L'%')) {
        replaceAllInPlace(out, 8192, L"%name", APP_NAME);
        replaceAllInPlace(out, 8192, L"%n", L"\r\n");
        replaceAllInPlace(out, 8192, L"%t", L"\t");
    }
    return out;
}

const WCHAR *langTranslateFmt(const WCHAR *key, const WCHAR *def, int nargs, ...) {
    WCHAR *out = langNextBuf();
    strCopy(out, 8192, langTranslate(key, def));
    va_list ap;
    va_start(ap, nargs);
    for (int i = 0; i < nargs; ++i) {
        const WCHAR *arg = va_arg(ap, const WCHAR *);
        WCHAR ph[8];
        _snwprintf(ph, COUNT_OF(ph), L"%%%d", i + 1);
        if (arg) replaceAllInPlace(out, 8192, ph, arg);
    }
    va_end(ap);
    return out;
}

const WCHAR *langGet(const WCHAR *key) { return langTranslate(key, key); }
const WCHAR *langGet1(const WCHAR *key, const WCHAR *a1) { return langTranslateFmt(key, key, 1, a1); }
const WCHAR *langGet2(const WCHAR *key, const WCHAR *a1, const WCHAR *a2) { return langTranslateFmt(key, key, 2, a1, a2); }
const WCHAR *langGet3(const WCHAR *key, const WCHAR *a1, const WCHAR *a2, const WCHAR *a3) { return langTranslateFmt(key, key, 3, a1, a2, a3); }
const WCHAR *langGet4(const WCHAR *key, const WCHAR *a1, const WCHAR *a2, const WCHAR *a3, const WCHAR *a4) { return langTranslateFmt(key, key, 4, a1, a2, a3, a4); }

void getLanguageList(WCHAR ***list, int *count) {
    *list = NULL; *count = 0;
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.langdir, L"*.ini");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    int cap = 16, n = 0;
    WCHAR **arr = (WCHAR **)calloc(cap, sizeof(WCHAR *));
    if (!arr) return;
    arr[n] = _wcsdup(L"English");
    n++;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            WCHAR name[128];
            strCopy(name, COUNT_OF(name), fd.cFileName);
            size_t l = wcslen(name);
            if (l > 4) name[l - 4] = 0;
            if (strEqI(name, L"English")) continue;
            if (n >= cap) {
                cap *= 2;
                arr = (WCHAR **)realloc(arr, cap * sizeof(WCHAR *));
            }
            arr[n++] = _wcsdup(name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    *list = arr;
    *count = n;
}

