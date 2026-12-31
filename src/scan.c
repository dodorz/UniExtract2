/* Universal Extractor 2 - C/WinAPI port: file type scanning */
#include "app.h"

#define HAS(s, sub) strContainsI((s), (sub))

/* ---------------- filetype result list ---------------- */
void filetypeAdd(const WCHAR *scanner, const WCHAR *type) {
    if (!type || !*type) return;
    WCHAR *t = _wcsdup(type);
    size_t l = wcslen(t);
    while (l >= 2 && t[l - 2] == L'\r' && t[l - 1] == L'\n') { t[l - 2] = 0; l -= 2; }
    if (l == 0) { free(t); return; }

    for (int i = 0; i < g_app.filetypeCount; ++i) {
        if (strEqI(g_app.filetype[i].scanner, scanner)) {
            StrBuf sb;
            sbInit(&sb);
            sbAppend(&sb, g_app.filetype[i].type);
            sbAppend(&sb, L"\r\n");
            sbAppend(&sb, t);
            free(g_app.filetype[i].type);
            g_app.filetype[i].type = sbDetach(&sb);
            free(t);
            return;
        }
    }
    if (g_app.filetypeCount >= g_app.filetypeCap) {
        int nc = g_app.filetypeCap ? g_app.filetypeCap * 2 : 8;
        g_app.filetype = (FileTypeEntry *)realloc(g_app.filetype, nc * sizeof(FileTypeEntry));
        g_app.filetypeCap = nc;
    }
    g_app.filetype[g_app.filetypeCount].scanner = _wcsdup(scanner);
    g_app.filetype[g_app.filetypeCount].type = t;
    g_app.filetypeCount++;
}

const WCHAR *filetypeGet(int bHeader, int width, StrBuf *out) {
    sbClear(out);
    for (int i = 0; i < g_app.filetypeCount; ++i) {
        if (out->len) sbAppend(out, L"\r\n\r\n");
        if (!bHeader) {
            sbAppend(out, g_app.filetype[i].type);
            continue;
        }
        WCHAR tmp[512];
        if (width > 0) {
            _snwprintf(tmp, COUNT_OF(tmp), L" %s ", g_app.filetype[i].scanner);
            int size = (width - (int)wcslen(tmp)) / 2;
            if (size < 0) size = 0;
            for (int j = 0; j < size; ++j) sbAppendChar(out, L'-');
            sbAppend(out, tmp);
            for (int j = 0; j < size; ++j) sbAppendChar(out, L'-');
        } else {
            sbAppend(out, g_app.filetype[i].scanner);
        }
        sbAppend(out, L"\r\n\r\n");
        sbAppend(out, g_app.filetype[i].type);
    }
    return sbStr(out);
}

/* ---------------- TrID ---------------- */
typedef int (__stdcall *TrID_LoadDefsPackFn)(const char *);
typedef int (__stdcall *TrID_SubmitFileAFn)(const char *);
typedef int (__stdcall *TrID_AnalyzeFn)(void);
typedef int (__stdcall *TrID_GetInfoFn)(int, int, char *);

static TrID_LoadDefsPackFn pTridLoad;
static TrID_SubmitFileAFn pTridSubmit;
static TrID_AnalyzeFn pTridAnalyze;
static TrID_GetInfoFn pTridGetInfo;

static char *wideToAcpDup(const WCHAR *s) {
    int n = WideCharToMultiByte(CP_ACP, 0, s, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    char *a = (char *)malloc((size_t)n);
    WideCharToMultiByte(CP_ACP, 0, s, -1, a, n, NULL, NULL);
    return a;
}

int tridLibLoad(void) {
    if (g_app.hTridDll) return 1;
    Cout(L"Loading TridLib");
    WCHAR dllPath[PATHBUF];
    pathJoin(dllPath, PATHBUF, g_app.bindir, L"TrIDLib.dll");
    HMODULE h = LoadLibraryW(dllPath);
    if (!h) { Cout(L"Failed to load TrIDLib.dll"); return 0; }
    pTridLoad = (TrID_LoadDefsPackFn)(void *)GetProcAddress(h, "TrID_LoadDefsPack");
    pTridSubmit = (TrID_SubmitFileAFn)(void *)GetProcAddress(h, "TrID_SubmitFileA");
    pTridAnalyze = (TrID_AnalyzeFn)(void *)GetProcAddress(h, "TrID_Analyze");
    pTridGetInfo = (TrID_GetInfoFn)(void *)GetProcAddress(h, "TrID_GetInfo");
    if (!pTridLoad || !pTridSubmit || !pTridAnalyze || !pTridGetInfo) {
        Cout(L"Failed to resolve TrIDLib exports");
        FreeLibrary(h);
        return 0;
    }
    char *dirA = wideToAcpDup(g_app.bindir);
    int loaded = pTridLoad(dirA);
    free(dirA);
    if (loaded < 1) {
        Cout(L"Failed to load Trid definitions");
        FreeLibrary(h);
        pTridLoad = NULL; pTridSubmit = NULL; pTridAnalyze = NULL; pTridGetInfo = NULL;
        return 0;
    }
    Cout(L"%d definitions loaded", loaded);
    g_app.hTridDll = (HANDLE)h;
    return 1;
}

int tridLibAnalyse(const WCHAR *sFile) {
    if (!tridLibLoad()) return 0;
    char *fileA = wideToAcpDup(sFile);
    pTridSubmit(fileA);
    free(fileA);
    pTridAnalyze();
    char buf[64] = { 0 };
    return pTridGetInfo(1, 0, buf);
}

const WCHAR *tridLibGetType(int index) {
    static WCHAR ring[8][1024];
    static int idx = 0;
    WCHAR *out = ring[idx = (idx + 1) % 8];
    out[0] = 0;
    if (!pTridGetInfo) return out;
    char buf[1024] = { 0 };
    pTridGetInfo(2, index, buf);
    MultiByteToWideChar(CP_ACP, 0, buf, -1, out, 1024);
    return out;
}

const WCHAR *tridLibGetExtension(int index) {
    static WCHAR ring[8][256];
    static int idx = 0;
    WCHAR *out = ring[idx = (idx + 1) % 8];
    out[0] = 0;
    if (!pTridGetInfo) return out;
    char buf[256] = { 0 };
    pTridGetInfo(3, index, buf);
    MultiByteToWideChar(CP_ACP, 0, buf, -1, out, 256);
    CharLowerW(out);
    return out;
}

void tridLibClose(void) {
    if (!g_app.hTridDll) return;
    FreeLibrary((HMODULE)g_app.hTridDll);
    g_app.hTridDll = NULL;
    pTridLoad = NULL; pTridSubmit = NULL; pTridAnalyze = NULL; pTridGetInfo = NULL;
}

int tridLibAnalyseSimple(const WCHAR *sFile, StrBuf *out) {
    sbClear(out);
    Cout(L"Analysing file %s", sFile);
    int n = tridLibAnalyse(sFile);
    if (n < 1) return 0;
    for (int i = 1; i <= n; ++i) {
        const WCHAR *t = tridLibGetType(i);
        Cout(L"--> %s", t);
        if (out->len) sbAppend(out, L"|");
        sbAppend(out, t);
    }
    return n;
}

int renameWithTridExtension(const WCHAR *path, int bAnalyse) {
    const WCHAR *dot = strLastChar(path, L'.');
    WCHAR ext[64] = { 0 };
    if (dot) strCopy(ext, COUNT_OF(ext), dot);
    if (wcslen(ext) > 4) ext[0] = 0;
    if (strEqI(ext, L".dll")) return 0;

    if (bAnalyse) tridLibAnalyse(path);
    const WCHAR *newExt = tridLibGetExtension(1);
    if (!newExt[0]) return 0;

    WCHAR dest[PATHBUF];
    if (dot) {
        size_t n = (size_t)(dot - path);
        if (n >= PATHBUF) n = PATHBUF - 1;
        memcpy(dest, path, n * sizeof(WCHAR));
        dest[n] = 0;
    } else {
        strCopy(dest, PATHBUF, path);
    }
    strCat(dest, PATHBUF, L".");
    strCat(dest, PATHBUF, newExt);
    if (strEqI(dest, path)) return 0;

    if (!ext[0]) Cout(L"Adding file extension .%s", newExt);
    else Cout(L"Changing file extension from %s to .%s", ext, newExt);
    if (!movePath(path, dest, 0, 0)) return 0;
    if (strEqI(path, g_app.file)) filenameParse(dest);
    return 1;
}

/* ---------------- TrID scan ---------------- */
void fileScanTrid(int analyze) {
    if (g_app.tridfailed) return;
    showTrayMessageBox(langGet1(L"SCANNING_FILE", L"TrID"));
    Cout(L"Starting file scan using TrID");

    if (g_app.extract) {
        int n = tridLibAnalyse(g_app.file);
        if (n == 0) {
            Cout(L"Unknown filetype!");
        } else {
            for (int i = 1; i <= n; ++i) {
                const WCHAR *sType = tridLibGetType(i);
                filetypeAdd(L"TrID", sType);
                if (g_app.appendext && i == 1) renameWithTridExtension(g_app.file, 0);
                if (analyze && i < 4) tridCompare(sType);
            }
        }
    } else {
        WCHAR cmd[PATHBUF * 2];
        _snwprintf(cmd, COUNT_OF(cmd), L"trid\\trid.exe \"%s\"%s", g_app.file, analyze ? L"" : L" -e");
        WCHAR *raw = fetchStdout(cmd, g_app.filedir, SW_HIDE, 0, 1, 0, 1);
        if (g_app.appendext) renameWithTridExtension(g_app.file, 1);

        StrBuf sFileType;
        sbInit(&sFileType);
        WCHAR *copy = _wcsdup(raw ? raw : L"");
        WCHAR *ctx = NULL;
        WCHAR *line = wcstok(copy, L"\r\n", &ctx);
        while (line) {
            if (strContains(line, L"%") || (!analyze && (strContainsI(line, L"Related URL") || strContainsI(line, L"Remarks")))) {
                if (sFileType.len) sbAppend(&sFileType, L"\r\n");
                sbAppend(&sFileType, line);
            }
            line = wcstok(NULL, L"\r\n", &ctx);
        }
        free(copy);
        free(raw);
        if (sFileType.len) {
            filetypeAdd(L"TrID", sbStr(&sFileType));
            if (analyze) tridCompare(sbStr(&sFileType));
        }
        sbFree(&sFileType);
    }

    deleteTrayMessageBox();
    fileScanUnixFile();
    g_app.tridfailed = 1;
}

/* ---------------- Unix file tool ---------------- */
void fileScanUnixFile(void) {
    showTrayMessageBox(langGet1(L"SCANNING_FILE", L"Unix File Tool"));
    Cout(L"Start file scan using unix file tool");
    WCHAR tool[PATHBUF], cmd[PATHBUF * 2];
    pathJoin(tool, PATHBUF, g_app.bindir, L"file.exe");
    if (!pathExists(tool)) pathJoin(tool, PATHBUF, g_app.bindir, L"file\\bin\\file.exe");
    _snwprintf(cmd, COUNT_OF(cmd), L"\"%s\" \"%s\"", tool, g_app.file);
    WCHAR *out = fetchStdout(cmd, g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    WCHAR sFileType[PATHBUF * 2] = { 0 };
    if (out) {
        strCopy(sFileType, COUNT_OF(sFileType), out);
        /* remove "<file>: " prefix */
        WCHAR prefix[PATHBUF + 4];
        _snwprintf(prefix, COUNT_OF(prefix), L"%s: ", g_app.file);
        WCHAR *hit = wcsstr(sFileType, prefix);
        if (hit) memmove(sFileType, hit + wcslen(prefix), (wcslen(hit + wcslen(prefix)) + 1) * sizeof(WCHAR));
        /* remove newlines */
        WCHAR *r = sFileType, *w = sFileType;
        while (*r) { if (*r != L'\r' && *r != L'\n') *w++ = *r; r++; }
        *w = 0;
        free(out);
    }
    if (sFileType[0] && !strEqI(sFileType, L"data")) filetypeAdd(L"Unix File Tool", sFileType);
    deleteTrayMessageBox();

    if (!g_app.extract) {
        if (g_app.appendext && (HAS(sFileType, L"text") || HAS(sFileType, L"ASCII"))) g_app.appendext = 0;
        return;
    }
    fileCompare(sFileType);
}

/* ---------------- MediaInfo ---------------- */
typedef void *(__stdcall *MediaInfoNewFn)(void);
typedef int (__stdcall *MediaInfoOpenFn)(void *, const wchar_t *);
typedef const wchar_t *(__stdcall *MediaInfoInformFn)(void *, int);
typedef void (__stdcall *MediaInfoDeleteFn)(void *);

void fileScanMediaInfo(void) {
    Cout(L"Start filescan using MediaInfo");
    showTrayMessageBox(langGet1(L"SCANNING_FILE", L"MediaInfo"));
    WCHAR dllPath[PATHBUF];
    pathJoin(dllPath, PATHBUF, g_app.bindir, L"MediaInfo.dll");
    HMODULE h = LoadLibraryW(dllPath);
    if (!h) { Cout(L"Failed to load %s", dllPath); return; }
    MediaInfoNewFn miNew = (MediaInfoNewFn)(void *)GetProcAddress(h, "MediaInfo_New");
    MediaInfoOpenFn miOpen = (MediaInfoOpenFn)(void *)GetProcAddress(h, "MediaInfo_Open");
    MediaInfoInformFn miInform = (MediaInfoInformFn)(void *)GetProcAddress(h, "MediaInfo_Inform");
    MediaInfoDeleteFn miDelete = (MediaInfoDeleteFn)(void *)GetProcAddress(h, "MediaInfo_Delete");
    if (!miNew || !miOpen || !miInform || !miDelete) { FreeLibrary(h); deleteTrayMessageBox(); return; }

    void *mi = miNew();
    miOpen(mi, g_app.file);
    const wchar_t *info = miInform(mi, 0);
    WCHAR *copy = _wcsdup(info ? info : L"");
    miDelete(mi);
    FreeLibrary(h);

    Cout(L"%s", copy);
    WCHAR *p = copy;
    int lines = 0;
    for (; *p; ++p) if (*p == L'\n') lines++;
    if (lines < 10) { free(copy); deleteTrayMessageBox(); return; }

    StrBuf sFileType;
    sbInit(&sFileType);
    WCHAR *ctx = NULL;
    WCHAR *line = wcstok(copy, L"\r\n", &ctx);
    while (line) {
        WCHAR *sep = wcsstr(line, L" : ");
        if (!sep) {
            int allSpace = 1;
            for (WCHAR *q = line; *q; ++q) if (!iswspace(*q)) { allSpace = 0; break; }
            if (!allSpace) sbAppendFmt(&sFileType, L"\r\n[%s]\r\n", line);
        } else {
            *sep = 0;
            WCHAR *name = line, *val = sep + 3;
            strTrim(name); strTrim(val);
            if (!strEqI(name, L"Complete name")) sbAppendFmt(&sFileType, L"%-24s%s\r\n", name, val);
        }
        line = wcstok(NULL, L"\r\n", &ctx);
    }
    filetypeAdd(L"MediaInfo", sbStr(&sFileType));
    sbFree(&sFileType);
    free(copy);
    deleteTrayMessageBox();
}

/* ---------------- Exeinfo PE ---------------- */
static void exeInfoHandlePatterns(const WCHAR *sFileType) {
    if (HAS(sFileType, L"Inno Setup")) { checkInno(); }
    else if (HAS(sFileType, L"WinAce / SFX Factory")) extract(TYPE_ACE, langGet2(L"TERM_SFX", L"ACE ", langGet(L"TERM_ARCHIVE")));
    else if (HAS(sFileType, L"Actual Installer")) extract(TYPE_ACTUAL, L"Actual Installer");
    else if (HAS(sFileType, L"Advanced Installer")) extract(TYPE_AI, L"Advanced Installer");
    else if (HAS(sFileType, L"FreeArc")) extract(TYPE_FREEARC, L"FreeArc");
    else if (HAS(sFileType, L"CreateInstall")) extract(TYPE_CI, L"CreateInstall");
    else if (HAS(sFileType, L"Excelsior Installer")) extract(TYPE_EI, L"Excelsior Installer");
    else if (HAS(sFileType, L"Ghost Installer Studio")) extract(TYPE_GHOST, L"Ghost Installer Studio");
    else if (HAS(sFileType, L"Gentee Installer") || HAS(sFileType, L"Installer VISE")) checkIE();
    else if (HAS(sFileType, L"Setup Factory")) { checkTotalObserver(L"Setup Factory"); checkIE(); }
    else if (HAS(sFileType, L"install4j")) bmsExtract(L"install4j");
    else if (HAS(sFileType, L"InstallAware")) extract(TYPE_7Z, L"InstallAware");
    else if (HAS(sFileType, L"Install Creator/Pro")) extract(TYPE_CIC, L"Clickteam Install Creator");
    else if (HAS(sFileType, L"InstallScript Setup Launcher")) extract(TYPE_ISCRIPT, L"InstallScript");
    else if (HAS(sFileType, L"InstallShield")) extract(TYPE_ISEXE, L"InstallShield");
    else if (HAS(sFileType, L"KGB SFX")) extract(TYPE_KGB, L"KGB SFX");
    else if (HAS(sFileType, L"Microsoft Visual C++ 7.0") && HAS(sFileType, L"Custom") && !HAS(sFileType, L"Hotfix")) extract(TYPE_VSSFX, L"Visual C++ SFX");
    else if (HAS(sFileType, L"Microsoft Visual C++ 6.0") && HAS(sFileType, L"Custom")) extract(TYPE_VSSFX_PATH, L"Visual C++ SFX");
    else if (HAS(sFileType, L"www.molebox.com")) extract(TYPE_MOLE, L"Mole Box");
    else if (HAS(sFileType, L"Netopsystems AG INSTALLER FEAD")) extract(TYPE_FEAD, L"Netopsystems FEAD");
    else if (HAS(sFileType, L"Nullsoft")) checkNSIS();
    else if (HAS(sFileType, L"RAR SFX")) extract(TYPE_RAR, L"RAR SFX");
    else if (HAS(sFileType, L"RoboForm Installer")) extract(TYPE_ROBO, L"RoboForm");
    else if (HAS(sFileType, L"WiX Installer")) extract(TYPE_WIX, L"WiX");
    else if (HAS(sFileType, L"SPx Method") || HAS(sFileType, L"Microsoft SFX CAB")) {
        if (HAS(sFileType, L"rename file *.exe as *.cab")) {
            createRenamedCopy(L"cab");
            check7z(langGet(L"TERM_SFX"), 0, 0, 0);
        } else {
            extract(TYPE_CAB, L"Microsoft SFX CAB");
        }
    }
    else if (HAS(sFileType, L"Overlay :  SWF flash object ver")) extract(TYPE_SWFEXE, L"Shockwave Flash");
    else if (HAS(sFileType, L"VMware ThinApp") || HAS(sFileType, L"Thinstall") || HAS(sFileType, L"ThinyApp Packager")) extract(TYPE_THINSTALL, L"ThinApp/Thinstall");
    else if (HAS(sFileType, L"Wise") || HAS(sFileType, L"PEncrypt 4.0")) extract(TYPE_WISE, L"Wise Installer");
    else if (HAS(sFileType, L"ZIP SFX") || (HAS(sFileType, L"WinZip") && HAS(sFileType, L"Sfx ver"))) extract(TYPE_ZIP, L"ZIP SFX");
    else if (HAS(sFileType, L"Enigma Virtual Box")) extract(TYPE_ENIGMA, L"Enigma Virtual Box");
    else if (HAS(sFileType, L".dmg  Mac OS")) extract(TYPE_7Z, L"DMG");
    else if (HAS(sFileType, L".pak  Chromium format")) extract(TYPE_7Z, L"Chromium Pak");
    else if (HAS(sFileType, L"Explorer cache file")) extract(TYPE_7Z, L"Explorer Thumbnail");
    else if (HAS(sFileType, L"PyInstaller")) extract(TYPE_7Z, L"PyInstaller");
    else if (HAS(sFileType, L"MSCF Cab file detected") || HAS(sFileType, L"VirtualBox Installer")) extract(TYPE_MSCF, L"MSCF");
    else if (HAS(sFileType, L"aspack")) unpackPacker(PACKER_ASPACK);
    else if (HAS(sFileType, L"Astrum InstallWizard") || HAS(sFileType, L"clickteam") ||
             HAS(sFileType, L"NE <- Windows 16bit") || HAS(sFileType, L"Enigma Protector"))
        terminateApp(USTATUS_NOTSUPPORTED, g_app.file, sFileType, sFileType);
    else if ((HAS(sFileType, L"Not packed") && !HAS(sFileType, L"Microsoft Visual C++")) ||
             HAS(sFileType, L"ELF executable") || HAS(sFileType, L"Microsoft Visual C# / Basic.NET") ||
             HAS(sFileType, L"Autoit") || HAS(sFileType, L"LE <- Linear Executable") ||
             HAS(sFileType, L"NOT EXE - Empty file") || HAS(sFileType, L"Native - System driver") ||
             HAS(sFileType, L"Denuvo protector") || HAS(sFileType, L"Kaspersky AV Pack") ||
             HAS(sFileType, L"TASM / MASM / FASM - assembler"))
        terminateApp(USTATUS_NOTPACKED, g_app.file, sFileType, sFileType);
    else if (HAS(sFileType, L"upx") && !HAS(sFileType, L"sign like")) unpackPacker(PACKER_UPX);
    else userDefCompare(sFileType, L"Exeinfo");
}

void fileScanExeInfo(int bUseCmd) {
    (void)bUseCmd;
    Cout(L"Start file scan using Exeinfo PE");
    showTrayMessageBox(langGet1(L"SCANNING_EXE", L"Exeinfo PE"));

    WCHAR logFile[PATHBUF], cmd[PATHBUF * 2];
    ensureDir(g_app.logdir);
    pathJoin(logFile, PATHBUF, g_app.logdir, L"exeinfo.log");
    DeleteFileW(logFile);
    _snwprintf(cmd, COUNT_OF(cmd), L"\"%sexeinfope.exe\" \"%s*\" /sx /log:\"%s\"", g_app.bindir, g_app.file, logFile);
    WCHAR *mutableCmd = _wcsdup(cmd);
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    if (CreateProcessW(NULL, mutableCmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, g_app.bindir, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, (DWORD)g_app.Timeout);
        TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    free(mutableCmd);

    WCHAR *fileType = readTextFileW(logFile);
    DeleteFileW(logFile);
    if (!fileType || !fileType[0] || strContainsI(fileType, L"File corrupted or Buffer Error")) {
        free(fileType);
        deleteTrayMessageBox();
        return;
    }

    deleteTrayMessageBox();

    if (strContains(fileType, g_app.filenamefull)) {
        /* remove filename and leading spaces / "  " */
        WCHAR *hit = wcsstr(fileType, g_app.filenamefull);
        if (hit) memmove(hit, hit + wcslen(g_app.filenamefull), (wcslen(hit + wcslen(g_app.filenamefull)) + 1) * sizeof(WCHAR));
        strTrim(fileType);
        if (wcslen(fileType) > 2) memmove(fileType, fileType + 2, (wcslen(fileType + 2) + 1) * sizeof(WCHAR));
    }
    if (HAS(fileType, L"Skipped")) { free(fileType); return; }
    if (!g_app.extract && HAS(fileType, L"file is not EXE or DLL")) { free(fileType); return; }

    filetypeAdd(L"Exeinfo PE", fileType);
    if (!g_app.extract) { free(fileType); return; }

    WCHAR *copy = _wcsdup(fileType);
    exeInfoHandlePatterns(copy);
    free(copy);
    free(fileType);
    Cout(L"No matches for known Exeinfo PE types");
}

/* ---------------- PEiD ---------------- */
typedef struct { const WCHAR *titlePart; HWND found; } FindWinCtx;

static BOOL CALLBACK enumWinProc(HWND hwnd, LPARAM lp) {
    FindWinCtx *ctx = (FindWinCtx *)lp;
    WCHAR title[256];
    GetWindowTextW(hwnd, title, COUNT_OF(title));
    if (wcsstr(title, ctx->titlePart)) { ctx->found = hwnd; return FALSE; }
    return TRUE;
}

static HWND findWindowByTitlePart(const WCHAR *part) {
    FindWinCtx ctx = { part, NULL };
    EnumWindows(enumWinProc, (LPARAM)&ctx);
    return ctx.found;
}

void fileScanPeid(const WCHAR *sType, int analyze) {
    Cout(L"Start file scan using PEiD (%s)", sType);
    showTrayMessageBox(langGet2(L"SCANNING_EXE", L"PEiD (", sType));

    const WCHAR *key = L"Software\\PEiD";
    DWORD exsig = 0, loadplugins = 0, stayontop = 0;
    int hasKey = regReadDword(HKEY_CURRENT_USER, key, L"ExSig", &exsig);
    regReadDword(HKEY_CURRENT_USER, key, L"LoadPlugins", &loadplugins);
    regReadDword(HKEY_CURRENT_USER, key, L"StayOnTop", &stayontop);
    regWriteDword(HKEY_CURRENT_USER, key, L"ExSig", 1);
    regWriteDword(HKEY_CURRENT_USER, key, L"LoadPlugins", 0);
    regWriteDword(HKEY_CURRENT_USER, key, L"StayOnTop", 0);

    WCHAR cmd[PATHBUF * 2];
    _snwprintf(cmd, COUNT_OF(cmd), L"\"%speid.exe\" -%s \"%s\"", g_app.bindir, sType, g_app.file);
    WCHAR *mutableCmd = _wcsdup(cmd);
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    WCHAR sFileType[PATHBUF] = { 0 };
    if (CreateProcessW(NULL, mutableCmd, NULL, NULL, FALSE, 0, NULL, g_app.bindir, &si, &pi)) {
        ULONGLONG start = GetTickCount64();
        HWND hw = NULL;
        while (GetTickCount64() - start < (ULONGLONG)g_app.Timeout) {
            if (!hw) hw = findWindowByTitlePart(L"PEiD v");
            if (hw) {
                /* find second Edit control (Edit2) */
                HWND edit = NULL;
                struct { HWND parent; HWND found; int index; int seen; } ec = { hw, NULL, 1, 0 };
                /* simple child enumeration */
                HWND child = NULL;
                int editIdx = 0;
                while ((child = FindWindowExW(hw, child, L"Edit", NULL)) != NULL) {
                    if (editIdx == 1) { edit = child; break; }
                    editIdx++;
                }
                if (edit) {
                    /* GetWindowText does not work for controls in another process;
                       use WM_GETTEXT (marshalled by the system for standard controls) */
                    DWORD_PTR copied = 0;
                    sFileType[0] = 0;
                    if (SendMessageTimeoutW(edit, WM_GETTEXT, COUNT_OF(sFileType),
                                            (LPARAM)sFileType, SMTO_ABORTIFHUNG, 200, &copied) && copied > 0) {
                        sFileType[COUNT_OF(sFileType) - 1] = 0;
                    }
                    if (sFileType[0] && !strEqI(sFileType, L"Scanning...")) break;
                }
            }
            if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break;
            Sleep(100);
        }
        if (hw) PostMessageW(hw, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(pi.hProcess, 2000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    free(mutableCmd);

    filetypeAdd(sType, sFileType);
    Cout(L"%s", sFileType);

    if (hasKey) {
        regWriteDword(HKEY_CURRENT_USER, key, L"ExSig", exsig);
        regWriteDword(HKEY_CURRENT_USER, key, L"LoadPlugins", loadplugins);
        regWriteDword(HKEY_CURRENT_USER, key, L"StayOnTop", stayontop);
    } else {
        regDeleteKeyTree(HKEY_CURRENT_USER, key);
    }
    deleteTrayMessageBox();

    if (!analyze) return;

    if (HAS(sFileType, L"Enigma Virtual Box")) extract(TYPE_ENIGMA, L"Enigma Virtual Box");
    else if (HAS(sFileType, L"ARJ SFX")) extract(TYPE_7Z, L"ARJ SFX");
    else if (HAS(sFileType, L"Gentee Installer")) checkIE();
    else if (HAS(sFileType, L"Inno Setup")) checkInno();
    else if (HAS(sFileType, L"Installer VISE")) extract(L"ie", L"Installer VISE");
    else if (HAS(sFileType, L"KGB SFX")) extract(TYPE_KGB, L"KGB SFX");
    else if (HAS(sFileType, L"Microsoft Visual C++ 7.0") && HAS(sFileType, L"Custom") && !HAS(sFileType, L"Hotfix")) extract(TYPE_VSSFX, L"Visual C++ SFX");
    else if (HAS(sFileType, L"Microsoft Visual C++ 6.0") && HAS(sFileType, L"Custom")) extract(TYPE_VSSFX_PATH, L"Visual C++ SFX");
    else if (HAS(sFileType, L"Nullsoft PiMP SFX")) checkNSIS();
    else if (strContains(sFileType, L"PEtite")) { if (!checkArj()) extract(TYPE_ACE, L"ACE SFX"); }
    else if (HAS(sFileType, L"RAR SFX")) extract(TYPE_RAR, L"RAR SFX");
    else if (HAS(sFileType, L"RoboForm Installer")) extract(TYPE_ROBO, L"RoboForm");
    else if (HAS(sFileType, L"Setup Factory 6.x")) extract(L"ie", L"Setup Factory");
    else if (HAS(sFileType, L"SPx Method") || HAS(sFileType, L"CAB SFX")) extract(TYPE_CAB, L"Microsoft SFX CAB");
    else if (HAS(sFileType, L"SuperDAT")) extract(TYPE_SUPERDAT, L"McAfee SuperDAT");
    else if (HAS(sFileType, L"Wise") || HAS(sFileType, L"PEncrypt 4.0")) extract(TYPE_WISE, L"Wise Installer");
    else if (HAS(sFileType, L"ZIP SFX")) extract(TYPE_ZIP, L"ZIP SFX");
    else if (HAS(sFileType, L"upx")) unpackPacker(PACKER_UPX);
    else if (HAS(sFileType, L"aspack")) unpackPacker(PACKER_ASPACK);
    else if (HAS(sFileType, L"Unable to open file")) g_app.isexe = 0;
}

/* ---------------- file(1) output comparison ---------------- */
void fileCompare(const WCHAR *s) {
    if (HAS(s, L"7 zip archive data") || HAS(s, L"7-zip archive data")) extract(TYPE_7Z, L"7-Zip");
    else if (HAS(s, L"RAR archive data")) extract(TYPE_RAR, L"RAR");
    else if (HAS(s, L"lzip compressed data")) extract(TYPE_LZ, L"LZIP");
    else if (HAS(s, L"Zip archive data") && !HAS(s, L"7")) extract(TYPE_ZIP, L"ZIP");
    else if (HAS(s, L"UHarc archive data")) extract(TYPE_UHA, L"UHARC");
    else if (HAS(s, L"Symbian installation file")) extract(TYPE_SIS, L"SymbianOS");
    else if (HAS(s, L"Zoo archive data")) extract(TYPE_ZOO, L"ZOO");
    else if (HAS(s, L"MS Outlook Express DBX file")) extract(TYPE_7Z, L"Outlook Express");
    else if (HAS(s, L"bzip2 compressed data")) extract(TYPE_7Z, L"bzip2", L"bz2");
    else if (HAS(s, L"ASCII cpio archive")) extract(TYPE_7Z, L"CPIO");
    else if (HAS(s, L"gzip compressed")) extract(TYPE_7Z, L"gzip", L"gz");
    else if (HAS(s, L"LZX compressed archive")) extract(TYPE_LZX, L"LZX");
    else if (HAS(s, L"ar archive")) extract(TYPE_7Z, L"AR");
    else if (HAS(s, L"ARJ archive")) extract(TYPE_7Z, L"ARJ");
    else if (HAS(s, L"POSIX tar archive")) extract(TYPE_7Z, L"Tar", L"tar");
    else if (HAS(s, L"LHa") && HAS(s, L"archive data")) extract(TYPE_7Z, L"LZH");
    else if (HAS(s, L"Macromedia Flash data")) extract(TYPE_SWF, L"Shockwave Flash");
    else if (HAS(s, L"PowerISO Direct-Access-Archive")) extractDiskImage(TYPE_DAA, L"DAA/GBI");
    else if (HAS(s, L"sfArk compressed Soundfont")) extract(TYPE_SFARK, L"sfArk");
    else if (HAS(s, L"SQLite")) extract(TYPE_SQLITE, L"SQLite");
    else if (HAS(s, L"XZ compressed data")) extract(TYPE_7Z, L"XZ", L"xz");
    else if (HAS(s, L"MS Windows HtmlHelp Data")) extract(TYPE_CHM, L"Compiled HTML");
    else if (HAS(s, L"MIME entity text") || HAS(s, L"mhtml")) extract(TYPE_7Z, L"MHTML");
    else if (HAS(s, L"MoPaQ")) checkTotalObserver(L"MPQ");
    else if (HAS(s, L"MIME entity")) check7z(L"Base 64", 0, 0, 0);
    else if ((HAS(s, L"RIFF") && !HAS(s, L"WAVE audio")) || HAS(s, L"MPEG v") || HAS(s, L"MPEG sequence") ||
             HAS(s, L"Microsoft ASF") || HAS(s, L"GIF image") || HAS(s, L"PNG image") || HAS(s, L"MNG video") ||
             HAS(s, L"ISO Media, MP4")) extract(TYPE_VIDEO, L"Video");
    else if (HAS(s, L"AAC,")) extract(TYPE_AUDIO, L"AAC Audio");
    else if (HAS(s, L"FLAC audio")) extract(TYPE_AUDIO, L"FLAC Audio");
    else if (HAS(s, L"Ogg data, Vorbis audio")) extract(TYPE_AUDIO, L"OGG Vorbis Audio");
    else if (HAS(s, L"Audio file") || HAS(s, L"Dolby Digital stream")) extract(TYPE_AUDIO, L"Audio");
    else if (HAS(s, L"ISO") && HAS(s, L"filesystem")) checkIso(0, 0);
    else userDefCompare(s, L"File");

    if (HAS(s, L"CDF V2 document")) return;
    if ((HAS(s, L"text") && (HAS(s, L"CRLF") || HAS(s, L"long lines") || HAS(s, L"ASCII"))) ||
        HAS(s, L"batch file") || HAS(s, L"XML") || HAS(s, L"HTML") || HAS(s, L"source") || HAS(s, L"Rich ") ||
        HAS(s, L"icon resource") || (HAS(s, L"bitmap") && !HAS(s, L"MGR bitmap")) ||
        HAS(s, L"WAVE audio") || HAS(s, L"boot sector;") || HAS(s, L"shortcut") || HAS(s, L"empty") ||
        HAS(s, L"directory") || HAS(s, L"BitTorrent file") || HAS(s, L"Standard MIDI data") ||
        HAS(s, L"MSVC program database"))
        terminateApp(USTATUS_NOTPACKED, g_app.file, g_app.fileext, s);

    if (HAS(s, L"MS-DOS executable")) terminateApp(USTATUS_NOTSUPPORTED, g_app.file, s, s);
}

/* ---------------- TrID output comparison ---------------- */
void tridCompare(const WCHAR *s) {
    Cout(L"--> %s", s);
    if (HAS(s, L"7-Zip compressed archive")) extract(TYPE_7Z, L"7-Zip");
    else if (HAS(s, L"Android Package")) extract(TYPE_7Z, L"Android Package");
    else if (HAS(s, L"ARJ compressed archive")) extract(TYPE_7Z, L"ARJ");
    else if (HAS(s, L"asar Electron Archive")) extract(TYPE_7Z, L"ASAR");
    else if (HAS(s, L"BZA compressed") || HAS(s, L"GZA compressed")) extract(TYPE_7Z, L"BGA");
    else if (HAS(s, L"bzip2 compressed archive")) extract(TYPE_7Z, L"bzip2", L"bz2");
    else if (HAS(s, L"HBuilder language package")) extract(TYPE_7Z, L"Chromium Pak");
    else if (HAS(s, L"CPIO Archive")) extract(TYPE_7Z, L"CPIO");
    else if (HAS(s, L"Debian Linux Package")) extract(TYPE_7Z, L"Debian");
    else if (HAS(s, L"Disk Image (Macintosh)")) extract(TYPE_7Z, L"Macintosh Disk Image");
    else if (HAS(s, L"GZipped")) extract(TYPE_7Z, L"gzip", L"gz");
    else if (HAS(s, L"LHARC/LZARK compressed archive")) extract(TYPE_7Z, L"LZH");
    else if (HAS(s, L"UNIX Compressed")) extract(TYPE_7Z, L"LZW", L"Z");
    else if (HAS(s, L"RPM Package")) extract(TYPE_7Z, L"RPM");
    else if (HAS(s, L"TAR - Tape ARchive")) extract(TYPE_7Z, L"Tar", L"tar");
    else if (HAS(s, L"VirtualBox Disk Image") || HAS(s, L"Virtual HD image") || HAS(s, L"VMware 4 Virtual Disk")) extract(TYPE_7Z, L"Disk Image");
    else if (HAS(s, L"Windows Imaging Format")) extract(TYPE_7Z, L"WIM");
    else if (HAS(s, L"xz compressed container")) extract(TYPE_7Z, L"XZ", L"xz");
    else if (HAS(s, L"ACE compressed archive") || HAS(s, L"ACE Self-Extracting Archive")) extract(TYPE_ACE, L"ACE");
    else if (HAS(s, L"ALZip compressed archive")) checkAlz();
    else if (HAS(s, L"BCM compressed")) extract(TYPE_BCM, L"BCM");
    else if (HAS(s, L"Android boot image")) extract(TYPE_BOOTIMG, L"Android boot Image");
    else if (HAS(s, L"LZIP compressed archive")) extract(TYPE_LZ, L"LZIP");
    else if (HAS(s, L"Microsoft Cabinet Archive") || HAS(s, L"IncrediMail letter/ecard")) extract(TYPE_CAB, L"Microsoft CAB");
    else if (HAS(s, L"Magic ISO Universal Image Format")) extractDiskImage(TYPE_UIF, L"UIF");
    else if (HAS(s, L"MAME Compressed Hard Disk image")) extractDiskImage(TYPE_CHD, L"MAME CHD");
    else if (HAS(s, L"Generic PC disk image") || HAS(s, L"WinImage compressed disk image") || HAS(s, L"CDImage") ||
             HAS(s, L"CD image") || HAS(s, L"null bytes") || HAS(s, L"Nero Burning ROM") || HAS(s, L"Error Code Modeler")) {
        checkIso(0, 0);
        check7z(L"Disk Image", 1, 0, 0);
    }
    else if (HAS(s, L"PowerISO Direct-Access-Archive") || HAS(s, L"gBurner Image")) extractDiskImage(TYPE_DAA, L"DAA/GBI");
    else if (HAS(s, L"DGCA Digital G Codec Archiver")) extract(TYPE_DGCA, L"DGCA");
    else if (HAS(s, L"FMOD Sample Bank Format")) extract(TYPE_FSB, L"FMOD");
    else if (HAS(s, L"Gentee Installer executable") || HAS(s, L"Installer VISE executable") || HAS(s, L"Setup Factory")) checkIE();
    else if (HAS(s, L"Windows Help File")) { extract(TYPE_HLP, L"Windows Help", L"", 0, 1); extract(TYPE_CHM, L"Compiled HTML Help"); }
    else if (HAS(s, L"Reflexive Arcade Installer")) extract(TYPE_RAI, L"Reflexive Arcade");
    else if (HAS(s, L"InstallForge Installer")) extract(TYPE_FORGE, L"InstallForge");
    else if (HAS(s, L"InstallShield Z archive")) { if (!strEqI(g_app.fileext, L"z")) createRenamedCopy(L"z"); checkTotalObserver(L"InstallShield Z"); }
    else if (HAS(s, L"InstallShield compressed archive")) extract(TYPE_ISCAB, L"InstallShield CAB");
    else if (HAS(s, L"ISo Zipped format")) extractDiskImage(TYPE_ISZ, L"Zipped ISO");
    else if (HAS(s, L"KGB archive")) extract(TYPE_KGB, L"KGB");
    else if (HAS(s, L"lzop compressed")) extract(TYPE_LZO, L"LZO");
    else if (HAS(s, L"LZX Amiga compressed archive")) extract(TYPE_LZX, L"LZX");
    else if (HAS(s, L"MIME HTML archive format") || HAS(s, L"E-Mail message")) extract(TYPE_7Z, L"MHTML");
    else if (HAS(s, L"Microsoft Windows Installer merge module")) extract(TYPE_MSM, L"Windows Installer (MSM)");
    else if (HAS(s, L"Microsoft Windows Installer") || HAS(s, L"Generic OLE2 / Multistream Compound")) extract(TYPE_MSI, L"Windows Installer (MSI)");
    else if (HAS(s, L"Windows Installer Patch")) extract(TYPE_MSP, L"Windows Installer (MSP)");
    else if (HAS(s, L"MPQ Archive - Blizzard game data")) checkTotalObserver(L"MPQ");
    else if (HAS(s, L"HTC NBH ROM Image")) extract(TYPE_NBH, L"NBH");
    else if (HAS(s, L"Outlook Express Database")) extract(TYPE_7Z, L"Outlook Express");
    else if (HAS(s, L"Portable Document Format")) extract(TYPE_PDF, L"PDF");
    else if (HAS(s, L"PEA compressed archive")) extract(TYPE_PEA, L"Pea");
    else if (HAS(s, L"RAR compressed archive")) extract(TYPE_RAR, L"RAR");
    else if (HAS(s, L"Artemis engine resource archive")) checkGarbro(L"Artemis Game Archive");
    else if (HAS(s, L"BGI (Buriko General Interpreter) engine")) checkGarbro(NULL);
    else if (HAS(s, L"Broken Age package")) checkGame(0, 0);
    else if (HAS(s, L"Bruns Engine encrypted") || HAS(s, L"Ultramarine 3 encrypted audio file")) checkGarbro(NULL);
    else if (HAS(s, L"ClsFileLink") || HAS(s, L"ERISA archive file")) { checkGarbro(L"ERISA Game Archive"); extract(TYPE_ARC_CONV, L"ERISA Game Archive"); }
    else if (HAS(s, L"KiriKiri Adventure Game System Package")) { checkGarbro(L"KiriKiri Package"); extract(TYPE_ARC_CONV, L"KiriKiri Package"); }
    else if (HAS(s, L"Livemaker Engine main game executable")) checkGarbro(L"Livemaker Game");
    else if (HAS(s, L"NScripter archive, version 1")) checkGarbro(L"NScripter Package");
    else if (HAS(s, L"Pajamas Adventure System game data archive")) checkGarbro(L"Pajamas Game Archive");
    else if (HAS(s, L"Ren'Py data file")) extract(TYPE_RPA, L"Ren'Py");
    else if (HAS(s, L"RPG Maker") && !HAS(s, L"MV encrypted")) extract(TYPE_RGSS, L"RPG Maker Game");
    else if (HAS(s, L"Telltale Games ressource archive")) extract(TYPE_TTARCH, L"Telltale Game");
    else if (HAS(s, L"Unreal Package")) extract(TYPE_UNREAL, L"Unreal Engine");
    else if (HAS(s, L"Valve package") || HAS(s, L"WAD3 game data") || HAS(s, L"Valve Source map") || HAS(s, L"Valve Source BSP")) checkTotalObserver(L"Valve");
    else if (HAS(s, L"Visionaire Studio V3 archive")) extract(TYPE_VISIONAIRE3, L"Visionaire Studio V3 Game");
    else if (HAS(s, L"Wintermute Engine data")) extract(TYPE_DCP, L"Wintermute Engine Game");
    else if (HAS(s, L"Wolf RPG Editor")) { checkGarbro(L"Wolf RPG Editor Game"); extract(TYPE_WOLF, L"Wolf RPG Editor Game"); }
    else if (HAS(s, L"YU-RIS Script Engine")) { checkGarbro(L"YU-RIS Game"); extract(TYPE_ARC_CONV, L"YU-RIS Game"); }
    else if (HAS(s, L"sfArk compressed SoundFont")) extract(TYPE_SFARK, L"sfArk");
    else if (HAS(s, L"EPOC Installation package")) extract(TYPE_SIS, L"SymbianOS");
    else if (HAS(s, L"MacBinary")) extract(TYPE_7Z, L"MacBinary");
    else if (HAS(s, L"Macromedia Flash Player")) extract(TYPE_SWF, L"Shockwave Flash");
    else if (HAS(s, L"UHARC compressed archive")) extract(TYPE_UHA, L"UHARC");
    else if (HAS(s, L"BinHex encoded")) extract(TYPE_7Z, L"BinHex");
    else if (HAS(s, L"PHP source")) check7z(L"Phar", 0, 0, 0);
    else if (HAS(s, L"Web ARChive")) extract(TYPE_7Z, L"Web Archive");
    else if (HAS(s, L"Windows Update Package")) extract(TYPE_MSU, L"Windows Update");
    else if (HAS(s, L"Wise Installer Executable")) extract(TYPE_WISE, L"Wise Installer");
    else if (HAS(s, L"ZIP compressed archive") || HAS(s, L"Winzip Win32 self-extracting archive")) extract(TYPE_ZIP, L"ZIP");
    else if (HAS(s, L"ZOO compressed archive")) extract(TYPE_ZOO, L"ZOO");
    else if (HAS(s, L"ZPAQ compressed archive")) extract(TYPE_ZPAQ, L"ZPAQ");
    else if (HAS(s, L"LZMA compressed archive") || HAS(s, L"Windows Thumbnail Database")) check7z(NULL, 0, 0, 0);
    else if (HAS(s, L"Enigma Virtual Box virtualized executable")) extract(TYPE_ENIGMA, L"Enigma Virtual Box");
    else if (HAS(s, L"FreeArc compressed archive")) extract(TYPE_FREEARC, L"FreeArc");
    else if (HAS(s, L"InstallShield setup")) extract(TYPE_ISEXE, L"InstallShield");
    else if (HAS(s, L"audio") || HAS(s, L"FLAC lossless")) extract(TYPE_AUDIO, L"Audio");
    else if (HAS(s, L"Smacker movie/video") || HAS(s, L"Bink video")) extract(TYPE_VIDEO_CONVERT, L"Video");
    else if (HAS(s, L"Video") || HAS(s, L"QuickTime Movie") || HAS(s, L"Matroska") || HAS(s, L"Material Exchange Format") ||
             HAS(s, L"Windows Media (generic)") || HAS(s, L"GIF animated") || HAS(s, L"MPEG-2 Transport Stream")) extract(TYPE_VIDEO, L"Video");
    else if (HAS(s, L"null bytes") || HAS(s, L"phpMyAdmin SQL dump") || HAS(s, L"ELF Executable and Linkable format") ||
             HAS(s, L"Generic XML") || HAS(s, L"Microsoft Program DataBase") || HAS(s, L"Windows Minidump") ||
             HAS(s, L"Windows Shortcut") || HAS(s, L"JPEG bitmap") || HAS(s, L"Windows Registry Data") ||
             HAS(s, L"X509 Certificate") || HAS(s, L"Linux/UNIX shell script"))
        terminateApp(USTATUS_NOTPACKED, g_app.file, g_app.fileext, s);
    else if (HAS(s, L"Long Range ZIP") || HAS(s, L"Kremlin Encrypted File") || HAS(s, L"Foxit Reader Add-on"))
        terminateApp(USTATUS_NOTSUPPORTED, g_app.file, g_app.fileext, s);
    else if (!g_app.isexe && (HAS(s, L"Executable") || HAS(s, L"(.EXE)"))) isExe();
    else userDefCompare(s, L"Trid");
}

/* ---------------- user definitions (def/registry.ini) ---------------- */
void userDefCompare(const WCHAR *sFileType, const WCHAR *section) {
    for (int d = 0; d < g_app.aDefDirCount; ++d) {
        WCHAR iniPath[PATHBUF];
        pathJoin(iniPath, PATHBUF, g_app.aDefDirs[d], L"registry.ini");
        WCHAR **keys = NULL, **vals = NULL;
        int n = 0;
        iniReadSection(iniPath, section, &keys, &vals, &n);
        if (n <= 0) {
            Cout(L"Could not load custom %s definitions from %s", section, g_app.aDefDirs[d]);
            continue;
        }
        Cout(L"Loaded %s definitions from %s", section, g_app.aDefDirs[d]);
        for (int i = 0; i < n; ++i) {
            if (strContainsI(sFileType, vals[i])) extract(keys[i], NULL, NULL, 0, 0);
        }
        iniFreeSection(keys, vals, n);
    }
}

/* ---------------- extension based checks ---------------- */
void initialCheckExt(void) {
    if (!g_app.extract) return;
    if (strEqI(g_app.fileext, L"001")) {
        WCHAR probe[PATHBUF];
        _snwprintf(probe, PATHBUF, L"%s\\%s.002", g_app.filedir, g_app.filename);
        if (pathExists(probe)) check7z(NULL, 0, 0, 0);
    } else if (strEqI(g_app.fileext, L"ipk") || strEqI(g_app.fileext, L"tbz2") || strEqI(g_app.fileext, L"tgz") ||
               strEqI(g_app.fileext, L"tz") || strEqI(g_app.fileext, L"tlz") || strEqI(g_app.fileext, L"txz")) {
        extract(TYPE_CTAR, L"Compressed Tar");
    } else if (strEqI(g_app.fileext, L"bin") || strEqI(g_app.fileext, L"cdi") || strEqI(g_app.fileext, L"mdf")) {
        checkIso(0, 0);
        check7z(L"Disk Image", 1, 0, 0);
    } else if (strEqI(g_app.fileext, L"dmg")) {
        extract(TYPE_7Z, L"DMG Image");
    } else if (strEqI(g_app.fileext, L"cue") || strEqI(g_app.fileext, L"gdi") || strEqI(g_app.fileext, L"iso") || strEqI(g_app.fileext, L"mds")) {
        check7z(L"Disk Image", 1, 0, 0);
        checkIso(0, 0);
    } else if (strEqI(g_app.fileext, L"unitypackage")) {
        extract(TYPE_UNITYPACKAGE, L"Unity Engine Asset Package");
    }
}

void checkExt(void) {
    for (int d = 0; d < g_app.aDefDirCount; ++d) {
        WCHAR iniPath[PATHBUF];
        pathJoin(iniPath, PATHBUF, g_app.defdir, L"registry.ini");
        WCHAR **keys = NULL, **vals = NULL;
        int n = 0;
        iniReadSection(iniPath, L"Extensions", &keys, &vals, &n);
        if (n <= 0) {
            Cout(L"Could not load definition registry from %s", g_app.aDefDirs[d]);
            continue;
        }
        for (int i = 0; i < n; ++i) {
            WCHAR *copy = _wcsdup(keys[i]);
            WCHAR *ctx = NULL;
            WCHAR *tok = wcstok(copy, L",", &ctx);
            while (tok) {
                strTrim(tok);
                if (strEqI(g_app.fileext, tok)) extract(vals[i], NULL, NULL, 0, 0);
                tok = wcstok(NULL, L",", &ctx);
            }
            free(copy);
        }
        iniFreeSection(keys, vals, n);
    }
}



