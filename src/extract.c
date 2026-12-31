/* Universal Extractor 2 - C/WinAPI port: extraction engine */
#include "app.h"

#define HAS(s, sub) strContainsI((s), (sub))
#define BIN(fmt, ...) (_snwprintf(cmd, COUNT_OF(cmd), fmt, __VA_ARGS__), cmd)

static WCHAR cmd[PATHBUF * 4];

static const WCHAR *safeLang(const WCHAR *key) { return langGet(key); }

/* Build command string safely with full helper paths */
static void binCmd(StrBuf *sb, const WCHAR *exeName, const WCHAR *fmt, ...) {
    WCHAR exe[PATHBUF];
    if (exeName[0] == L'\\' || (exeName[0] && exeName[1] == L':')) {
        strCopy(exe, PATHBUF, exeName);
    } else {
        pathJoin(exe, PATHBUF, g_app.bindir, exeName);
    }
    sbAppendFmt(sb, L"\"%s\"", exe);
    WCHAR rest[PATHBUF * 2];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(rest, COUNT_OF(rest) - 1, fmt, ap);
    va_end(ap);
    rest[COUNT_OF(rest) - 1] = 0;
    sbAppend(sb, rest);
}

static void archCmd(StrBuf *sb, const WCHAR *exeName, const WCHAR *fmt, ...) {
    WCHAR exe[PATHBUF];
    pathJoin(exe, PATHBUF, g_app.archdir, exeName);
    sbAppendFmt(sb, L"\"%s\"", exe);
    WCHAR rest[PATHBUF * 2];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(rest, COUNT_OF(rest) - 1, fmt, ap);
    va_end(ap);
    rest[COUNT_OF(rest) - 1] = 0;
    sbAppend(sb, rest);
}

static void sysCmd(StrBuf *sb, const WCHAR *exeName, const WCHAR *fmt, ...) {
    WCHAR sysdir[PATHBUF], exe[PATHBUF];
    GetSystemDirectoryW(sysdir, PATHBUF);
    pathJoin(exe, PATHBUF, sysdir, exeName);
    sbAppendFmt(sb, L"\"%s\"", exe);
    WCHAR rest[PATHBUF * 2];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(rest, COUNT_OF(rest) - 1, fmt, ap);
    va_end(ap);
    rest[COUNT_OF(rest) - 1] = 0;
    sbAppend(sb, rest);
}

static void runSimple(const WCHAR *cmdline, const WCHAR *workdir, int showFlag, int useCmd, int useTee, int pattern, int initialShow) {
    runProcess(cmdline, workdir, showFlag, useCmd, useTee, pattern, initialShow, NULL);
}

static WCHAR *fetch(const WCHAR *cmdline, const WCHAR *workdir, int line) {
    return fetchStdout(cmdline, workdir, SW_HIDE, line, 0, 1, 0);
}

/* ================================================================ */
/* Start extraction                                                  */
/* ================================================================ */
void startExtraction(void) {
    Cout(L"------------------------------------------------------------");
    g_app.iUnicodeMode = UNICODE_NONE;

    if (pathIsDirectory(g_app.file)) {
        guiBatchAddDirectory(g_app.file);
        terminateApp(USTATUS_BATCH, NULL, NULL, NULL);
    }

    filenameParse(g_app.file);
    validateOutputDirectory();

    double sizeMB = 0;
    if (fileGetSizeMB(g_app.file, &sizeMB)) {
        if (sizeMB < 1.0) _snwprintf(g_app.sFileSize, COUNT_OF(g_app.sFileSize), L"%.2f KB", sizeMB * 1024.0);
        else _snwprintf(g_app.sFileSize, COUNT_OF(g_app.sFileSize), L"%.2f MB", sizeMB);
    }
    Cout(L"File size: %s", g_app.sFileSize);

    if (g_app.history) {
        writeHist(HISTORY_FILE, g_app.file);
        writeHist(HISTORY_DIR, g_app.outdir);
    }
    guiUpdateTrayTooltip(g_app.filenamefull);

    moveInputFileIfNecessary();

    g_app.isexe = 0;
    g_app.exefailed = 0;
    g_app.tridfailed = 0;
    g_app.innofailed = 0;
    g_app.arjfailed = 0;
    g_app.z7failed = 0;
    g_app.zipfailed = 0;
    g_app.iefailed = 0;
    g_app.gamefailed = 0;
    g_app.ttarchfailed = 0;
    g_app.unpackfailed = 0;
    g_app.filetypeCount = 0;

    if (g_app.sArcTypeOverride[0]) {
        extract(g_app.sArcTypeOverride, g_app.sArcTypeOverride, NULL, 0, 0);
        return;
    }

    initialCheckExt();
    if (strEqI(g_app.fileext, L"exe") || strEqI(g_app.fileext, L"dll")) isExe();
    fileScanTrid(g_app.extract);
    if (!g_app.exefailed) fileScanExeInfo(g_app.extract);

    if (!g_app.extract) {
        fileScanMediaInfo();
        terminateApp(USTATUS_FILEINFO, g_app.filenamefull, g_app.fileext, NULL);
    }

    checkIso(0, 0);
    checkGame(1, 1);
    checkTotalObserver(NULL);
    checkExt();
    check7z(NULL, 0, 0, 0);

    deleteTrayMessageBox();
    {
        StrBuf sb;
        sbInit(&sb);
        if (g_app.filetypeCount > 0) {
            WCHAR first[64];
            strCopy(first, COUNT_OF(first), g_app.filetype[0].type);
            first[45] = 0;
            _snwprintf(cmd, COUNT_OF(cmd), L"%s; %s", g_app.fileext, first);
        } else {
            strCopy(cmd, COUNT_OF(cmd), g_app.fileext);
        }
        terminateApp(USTATUS_UNKNOWNEXT, g_app.file, cmd, NULL);
        sbFree(&sb);
    }
}

void isExe(void) {
    if (g_app.exefailed) return;
    g_app.isexe = 1;
    Cout(L"File seems to be executable");

    if (strEqI(g_app.file, g_app.sUniExtract) || strEqI(g_app.file, g_app.sUpdater) ||
        strEqI(g_app.file, g_app.sUpdaterNoAdmin)) {
        filetypeAdd(APP_NAME, APP_NAME);
        terminateApp(USTATUS_NOTPACKED, g_app.file, APP_NAME, APP_NAME);
    }

    fileScanExeInfo(g_app.extract);
    fileScanPeid(L"ext", g_app.extract);
    fileScanPeid(L"hard", g_app.extract);
    g_app.exefailed = 1;

    if (!g_app.extract) return;

    checkInno();
    checkIE();
    checkGame(1, 1);
    fileScanTrid(0);
    check7z(NULL, 0, 0, 0);

    WCHAR first[64] = { 0 };
    if (g_app.filetypeCount > 0) {
        strCopy(first, COUNT_OF(first), g_app.filetype[0].type);
        first[50] = 0;
    }
    terminateApp(USTATUS_UNKNOWNEXE, g_app.file, first, NULL);
}

/* ================================================================ */
/* Detection tests                                                   */
/* ================================================================ */
int check7z(const WCHAR *arcdisp, int bIsDiskImage, int returnSuccess, int returnFail) {
    if (g_app.z7failed) return 0;
    Cout(L"Testing 7zip");
    {
        WCHAR msg[256];
        _snwprintf(msg, COUNT_OF(msg), L"%s %s", langGet(L"TERM_TESTING"), (arcdisp && arcdisp[0]) ? arcdisp : L"7-Zip");
        showTrayMessageBox(msg);
    }
    StrBuf sb;
    sbInit(&sb);
    archCmd(&sb, L"7z.exe", L" l \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);

    int ok = ret && strContains(ret, L"Listing archive:") &&
             !(strContains(ret, L"Errors: ") && strContains(ret, L"Can not open the file as "));
    free(ret);
    if (ok) {
        deleteTrayMessageBox();
        if (bIsDiskImage) return extractDiskImage(TYPE_7Z, arcdisp, NULL) ? 1 : 0;
        if (arcdisp && arcdisp[0]) {
            extract(TYPE_7Z, arcdisp, NULL, returnSuccess, returnFail);
        } else if (strEqI(g_app.fileext, L"exe")) {
            /* check for InstallShield marker via another listing is skipped */
            extract(TYPE_7Z, L"7-Zip Installer Package", NULL, returnSuccess, returnFail);
        } else {
            extract(TYPE_7Z, L"7-Zip Archive", NULL, returnSuccess, returnFail);
        }
        return 1;
    }
    deleteTrayMessageBox();
    g_app.z7failed = 1;
    return 0;
}

int checkAlz(void) {
    Cout(L"Testing ALZ");
    showTrayMessageBox(L"Testing ALZ Archive");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"unalz.exe", L" -l \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    deleteTrayMessageBox();
    int ok = ret && strContains(ret, L"Listing archive:") && !strContainsI(ret, L"corrupted file") &&
             !strContainsI(ret, L"file open error");
    free(ret);
    if (ok) extract(TYPE_ALZ, NULL, NULL, 0, 0);
    return 0;
}

int checkArj(void) {
    if (g_app.arjfailed) return 0;
    Cout(L"Testing ARJ");
    showTrayMessageBox(L"Testing SFX ARJ Archive");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"arj.exe", L" l \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    if (ret && strContains(ret, L"Archive created:")) {
        deleteTrayMessageBox();
        extract(TYPE_7Z, L"SFX ARJ Archive", NULL, 0, 0);
    }
    free(ret);
    deleteTrayMessageBox();
    g_app.arjfailed = 1;
    return 0;
}

void checkBin(void) {
    Cout(L"Searching additional .bin files to be extracted");
    WCHAR pattern[PATHBUF];
    _snwprintf(pattern, PATHBUF, L"%s\\data*.bin", g_app.filedir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;

    WCHAR savedFile[PATHBUF];
    strCopy(savedFile, PATHBUF, g_app.file);
    if (promptBox(MB_ICONINFORMATION | MB_YESNO, L"NSIS_BINFILES", 2, g_app.file, g_app.filenamefull)) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            WCHAR f[PATHBUF];
            pathJoin(f, PATHBUF, g_app.filedir, fd.cFileName);
            filenameParse(f);
            extract(TYPE_7Z, L".bin Archive", NULL, 1, 1);
        } while (FindNextFileW(h, &fd));
    }
    FindClose(h);
    filenameParse(savedFile);
    terminateApp(USTATUS_SUCCESS, g_app.filenamefull, L"NSIS", L"NSIS");
}

int checkGarbro(const WCHAR *arcdisp) {
    if (!hasNetFramework(L"4.6", 0)) return 0;
    Cout(L"Testing GARbro");
    showTrayMessageBox(L"Testing GARbro Archive");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"GARbro\\GARbro.Console.exe", L" l \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    int ok = ret && !strContains(ret, L"Error: Input file has an unknown format") &&
             !strContains(ret, L"Error: Archive is empty") && !strContainsI(ret, L"Error:");
    free(ret);
    sbFree(&sb);
    if (ok) {
        sbInit(&sb);
        binCmd(&sb, L"GARbro\\GARbro.Console.exe", L" i \"%s\"", g_app.file);
        WCHAR *info = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, -1, 0, 0, 0);
        sbFree(&sb);
        if (info) {
            strTrim(info);
            if (strEqI(info, L"ZIP")) check7z(NULL, 0, 0, 0);
            WCHAR disp[512];
            if (arcdisp && arcdisp[0]) strCopy(disp, COUNT_OF(disp), arcdisp);
            else _snwprintf(disp, COUNT_OF(disp), L"%s Game File", info);
            free(info);
            extract(TYPE_GARBRO, disp, NULL, 0, 0);
        }
    }
    deleteTrayMessageBox();
    return 0;
}

int checkGame(int bUseGaup, int bUseGarbro) {
    if (g_app.gamefailed) return 0;
    if (bUseGarbro) checkGarbro(NULL);

    Cout(L"Testing Game archive");
    showTrayMessageBox(L"Testing Game Package");

    if (bUseGaup) {
        StrBuf sb;
        sbInit(&sb);
        binCmd(&sb, L"quickbms.exe", L" -l \"%sgaup_pro.wcx\" \"%s\"", g_app.bindir, g_app.file);
        WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, -1, 0, 0, 0);
        sbFree(&sb);
        int bad = !ret || !*ret || strContainsI(ret, L"Target directory:") || strContainsI(ret, L"0 files found") ||
                  strContainsI(ret, L"Error") || strContainsI(ret, L"exception occured") ||
                  strContainsI(ret, L"not supported");
        free(ret);
        if (!bad) {
            deleteTrayMessageBox();
            extract(TYPE_QBMS, L"Game Package", L"gaup_pro.wcx", 0, 1);
        }
    }
    g_app.gamefailed = 1;

    if (g_app.silentmode && _wtoi(g_app.sMethodSelectOverride) < 1) {
        Cout(L"INFO: File may be extractable via BMS script, but user input is needed. Disable silent mode to try this method.");
        deleteTrayMessageBox();
        return 0;
    }

    /* Query BMS.db via sqlite3.exe for matching scripts */
    StrBuf sql;
    sbInit(&sql);
    sbAppendFmt(&sql, L"SELECT n.Name FROM Names n, Scripts s, Extensions e WHERE s.SID = e.EID AND s.SID = n.NID AND e.Extension= '%s' ORDER BY n.Name;", g_app.fileext);
    StrBuf scmd;
    sbInit(&scmd);
    binCmd(&scmd, L"sqlite3.exe", L" \"%sBMS.db\" \"%s\"", g_app.bindir, sbStr(&sql));
    WCHAR *rows = fetchStdout(sbStr(&scmd), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sql);
    sbFree(&scmd);
    if (rows && *rows) {
        WCHAR *names[256];
        int count = 0;
        WCHAR *copy = _wcsdup(rows);
        WCHAR *ctx = NULL;
        WCHAR *tok = wcstok(copy, L"\r\n", &ctx);
        while (tok && count < 256) { names[count++] = tok; tok = wcstok(NULL, L"\r\n", &ctx); }
        if (count > 0) {
            const WCHAR *sel = guiMethodSelectList(L"Game Package", (const WCHAR *const *)names, count, langGet(L"METHOD_GAME_NOGAME"), L"METHOD_GAME_LABEL");
            if (sel && *sel) bmsExtract(sel);
        }
        free(copy);
    }
    free(rows);
    deleteTrayMessageBox();
    return 0;
}

int checkIE(void) {
    if (g_app.iefailed) return 0;
    Cout(L"Testing InstallExplorer");
    showTrayMessageBox(L"Testing InstallExplorer Installer");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"quickbms.exe", L" -l \"%sInstExpl.wcx\" \"%s\"", g_app.bindir, g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    deleteTrayMessageBox();

    int bad = !ret || !*ret || strContainsI(ret, L"Target directory:") || strContainsI(ret, L"0 files found") ||
              strContainsI(ret, L"Error") || strContainsI(ret, L"exception occured") ||
              strContainsI(ret, L"not supported") || strContainsI(ret, L"crash occurred");
    free(ret);
    if (bad) { g_app.iefailed = 1; return 0; }
    extract(TYPE_QBMS, L"InstallExplorer Installer", L"InstExpl.wcx", 0, 0);
    return 1;
}

int checkInno(void) {
    if (g_app.innofailed) return 0;
    Cout(L"Testing Inno Setup");
    showTrayMessageBox(L"Testing Inno Setup Installer");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"innoextract.exe", L" -i \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    deleteTrayMessageBox();
    if (ret && !strContains(ret, L"Not a supported Inno Setup installer!")) {
        int gog = strContains(ret, L"GOG.com game ID is");
        free(ret);
        extract(TYPE_INNO, L"Inno Setup Installer", gog ? L"gog" : NULL, 0, 0);
        return 1;
    }
    free(ret);
    g_app.innofailed = 1;
    checkIE();
    return 0;
}

int checkInstallShieldCab(void) {
    Cout(L"Testing InstallShield CAB");
    WCHAR found[PATHBUF];
    if (!fileSearchFirst(g_app.filedir, L"data*.cab", found, PATHBUF)) return 0;
    strCopy(g_app.file, PATHBUF, found);
    extract(TYPE_ISCAB, L"InstallShield CAB Archive", NULL, 0, 0);
    return 1;
}

int checkIso(int returnSuccess, int returnFail) {
    if (g_app.isofailed) return 0;
    Cout(L"Testing image file");
    showTrayMessageBox(L"Testing Disk Image");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"quickbms.exe", L" -l \"%sIso.wcx\" \"%s\"", g_app.bindir, g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    deleteTrayMessageBox();
    int bad = !ret || !*ret || strContains(ret, L"Target directory:") || strContains(ret, L"0 files found") ||
              strContainsI(ret, L"exception occured") || strContainsI(ret, L"not supported by this WCX plugin");
    free(ret);
    if (bad) { g_app.isofailed = 1; return 0; }
    extract(TYPE_QBMS, L"Disk Image", L"Iso.wcx", returnSuccess, returnFail);
    return 1;
}

int checkLessmsi(void) {
    if (!hasNetFramework(L"4", 0)) return 0;
    Cout(L"Testing lessmsi");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"lessmsi\\lessmsi.exe", L" l -t File \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.outdir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    int ok = ret && *ret && !strContains(ret, L"Error: ");
    free(ret);
    return ok;
}

int checkNSIS(void) {
    Cout(L"Testing NSIS");
    showTrayMessageBox(L"Testing NSIS Installer");
    StrBuf sb;
    sbInit(&sb);
    archCmd(&sb, L"7z.exe", L" l \"%s\"", g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    int ok = ret && strContains(ret, L"Listing archive:") && !strContains(ret, L"Can not open the file as");
    free(ret);
    if (ok) extract(TYPE_NSIS, L"NSIS Installer", NULL, 0, 0);
    deleteTrayMessageBox();
    checkIE();
    return 0;
}

int checkTotalObserver(const WCHAR *arcdisp) {
    if (g_app.observerfailed) return 0;
    Cout(L"Testing TotalObserver");
    showTrayMessageBox(L"Testing TotalObserver Archive");
    StrBuf sb;
    sbInit(&sb);
    binCmd(&sb, L"quickbms.exe", L" -l \"%sTotalObserver.wcx\" \"%s\"", g_app.bindir, g_app.file);
    WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sb);
    deleteTrayMessageBox();
    int bad = ret && (strContainsI(ret, L"not supported by this WCX plugin") || strContainsI(ret, L"0 files found") ||
                     strContainsI(ret, L"exception occured") || strContainsI(ret, L"EXCEPTION HANDLER"));
    free(ret);
    if (bad) { g_app.observerfailed = 1; return 0; }
    extract(TYPE_QBMS, arcdisp, L"TotalObserver.wcx", 0, 0);
    return 1;
}

/* ================================================================ */
/* unpack packed executables                                         */
/* ================================================================ */
void unpackPacker(const WCHAR *packer) {
    if (g_app.unpackfailed) return;
    g_app.unpackfailed = 1;

    createOutdir();
    WCHAR sName[PATHBUF], sPath[PATHBUF];
    _snwprintf(sName, PATHBUF, L"%s_%s", g_app.filename, langGet(L"TERM_UNPACKED"));
    _snwprintf(sPath, PATHBUF, L"%s\\%s.%s", g_app.outdir, sName, g_app.fileext);
    if (pathExists(sPath)) {
        WCHAR prefix[PATHBUF], dotExt[64];
        _snwprintf(prefix, PATHBUF, L"%s_", sName);
        _snwprintf(dotExt, COUNT_OF(dotExt), L".%s", g_app.fileext);
        pathTempFile(g_app.outdir, prefix, dotExt, sPath, PATHBUF);
    }
    if (!promptBox(MB_ICONQUESTION | MB_YESNO, L"UNPACK_PROMPT", 2, packer, pathFileName(sPath))) return;
    {
        WCHAR msg[256];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s %s", langGet(L"EXTRACTING"), packer, langGet(L"TERM_COMPRESSED"));
        showTrayMessageBox(msg);
    }

    StrBuf sb;
    sbInit(&sb);
    if (strEqI(packer, PACKER_UPX)) {
        binCmd(&sb, L"upx.exe", L" -d -k \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
        WCHAR tempext[64], tmpPath[PATHBUF];
        _snwprintf(tempext, COUNT_OF(tempext), L"%s~", g_app.fileext + (wcslen(g_app.fileext) > 0 ? wcslen(g_app.fileext) - 1 : 0));
        _snwprintf(tmpPath, PATHBUF, L"%s\\%s.%s", g_app.filedir, g_app.filename, tempext);
        if (pathExists(tmpPath)) {
            movePath(g_app.file, sPath, 0, 0);
            movePath(tmpPath, g_app.file, 0, 0);
        }
    } else if (strEqI(packer, PACKER_ASPACK)) {
        binCmd(&sb, L"AspackDie.exe", L" \"%s\" \"%s\" /NO_PROMPT", g_app.file, sPath);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    sbFree(&sb);
    deleteTrayMessageBox();

    if (pathExists(sPath)) {
        if (promptBox(MB_ICONQUESTION | MB_YESNO, L"UNPACK_AGAIN", 2, g_app.filenamefull, pathFileName(sPath))) {
            strCopy(g_app.file, PATHBUF, sPath);
            startExtraction();
        } else {
            terminateApp(USTATUS_SUCCESS, g_app.filenamefull, packer, packer);
        }
    } else {
        promptBox(MB_ICONERROR | MB_OK, L"UNPACK_FAILED", 1, g_app.filenamefull);
    }
}

/* ================================================================ */
/* cleanup                                                           */
/* ================================================================ */
void cleanupFiles(const WCHAR *const *files, int count, int mode, const WCHAR *destination) {
    if (!mode) return;
    WCHAR dest[PATHBUF];
    if (mode == OPTION_MOVE) {
        if (destination && destination[0]) strCopy(dest, PATHBUF, destination);
        else _snwprintf(dest, PATHBUF, L"%s\\%s", g_app.outdir, langGet(L"DIR_ADDITIONAL_FILES"));
    }

    for (int i = 0; i < count; ++i) {
        WCHAR full[PATHBUF];
        const WCHAR *f = files[i];
        if (!strContainsI(f, g_app.outdir)) _snwprintf(full, PATHBUF, L"%s\\%s", g_app.outdir, f);
        else strCopy(full, PATHBUF, f);

        /* folder wildcard: dir\* */
        size_t fl = wcslen(full);
        int folderWild = fl >= 2 && full[fl - 1] == L'*' && full[fl - 2] == L'\\';
        if (folderWild) full[fl - 1] = 0;

        if (strContains(full, L"*")) {
            WCHAR dir[PATHBUF], mask[PATHBUF];
            WCHAR *slash = wcsrchr(full, L'\\');
            if (!slash) continue;
            *slash = 0;
            strCopy(dir, PATHBUF, full);
            strCopy(mask, PATHBUF, slash + 1);
            *slash = L'\\';
            WCHAR pattern[PATHBUF];
            pathJoin(pattern, PATHBUF, dir, mask);
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW(pattern, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                    WCHAR item[PATHBUF];
                    pathJoin(item, PATHBUF, dir, fd.cFileName);
                    if (mode == OPTION_DELETE) {
                        Cout(L"Cleanup: Deleting %s", item);
                        if (pathIsDirectory(item)) dirRemoveRecursive(item);
                        else fileDeleteRetry(item, 0);
                    } else {
                        ensureDir(dest);
                        Cout(L"Cleanup: Moving %s to %s", item, dest);
                        if (pathIsDirectory(item)) dirMoveEx(item, dest, 1);
                        else {
                            WCHAR dst[PATHBUF];
                            pathJoin(dst, PATHBUF, dest, fd.cFileName);
                            movePath(item, dst, 1, 0);
                        }
                    }
                } while (FindNextFileW(h, &fd));
                FindClose(h);
            }
            continue;
        }

        if (!pathExists(full)) continue;
        if (mode == OPTION_DELETE) {
            Cout(L"Cleanup: Deleting %s", full);
            if (pathIsDirectory(full)) dirRemoveRecursive(full);
            else fileDeleteRetry(full, 0);
        } else {
            ensureDir(dest);
            Cout(L"Cleanup: Moving %s to %s", full, dest);
            WCHAR dst[PATHBUF];
            pathJoin(dst, PATHBUF, dest, pathFileName(full));
            if (pathIsDirectory(full)) dirMoveEx(full, dst, 1);
            else movePath(full, dst, 1, 0);
        }
    }
}

/* ================================================================ */
/* BMS scripts                                                       */
/* ================================================================ */
void bmsExtract(const WCHAR *name) {
    if (!name || !*name) return;
    Cout(L"Extracting using BMS script \"%s\"", name);

    WCHAR tempDir[PATHBUF];
    GetTempPathW(PATHBUF, tempDir);
    pathRemoveTrailingSep(tempDir);
    WCHAR bmsPath[PATHBUF];
    pathJoin(bmsPath, PATHBUF, tempDir, L"BMS.bms");

    StrBuf sql;
    sbInit(&sql);
    sbAppendFmt(&sql, L"SELECT s.Script FROM Scripts s, Names n WHERE s.SID = n.NID AND Name = '%s';", name);
    StrBuf scmd;
    sbInit(&scmd);
    binCmd(&scmd, L"sqlite3.exe", L" \"%sBMS.db\" \"%s\"", g_app.bindir, sbStr(&sql));
    WCHAR *script = fetchStdout(sbStr(&scmd), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
    sbFree(&sql);
    sbFree(&scmd);

    if (script && *script) {
        ensureParentDir(bmsPath);
        HANDLE h = CreateFileW(bmsPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            /* script text came from console output, write as UTF-8 */
            int n = WideCharToMultiByte(CP_UTF8, 0, script, -1, NULL, 0, NULL, NULL);
            char *a = (char *)malloc((size_t)n);
            if (a) {
                WideCharToMultiByte(CP_UTF8, 0, script, -1, a, n, NULL, NULL);
                WriteFile(h, a, (DWORD)(n - 1), &wr, NULL);
                free(a);
            }
            CloseHandle(h);
        }
        StrBuf sb;
        sbInit(&sb);
        binCmd(&sb, L"quickbms.exe", L" -l \"%s\" \"%s\"", bmsPath, g_app.file);
        WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, -1, 0, 0, 0);
        sbFree(&sb);
        int ok = ret && *ret && !strContains(ret, L"0 files found") && !strContainsI(ret, L"Error") &&
                 !strContainsI(ret, L"invalid") && !strContains(ret, L"expected: ");
        free(ret);
        if (ok) {
            WCHAR disp[512];
            _snwprintf(disp, COUNT_OF(disp), L"%s Package", name);
            extract(TYPE_QBMS, disp, NULL, 0, 0);
            DeleteFileW(bmsPath);
            return;
        }
    }
    free(script);
    DeleteFileW(bmsPath);
    terminateApp(USTATUS_FAILED, g_app.filenamefull, name, name);
}

/* ================================================================ */
/* Definition-file plugins                                           */
/* ================================================================ */
void replacePlaceholders(const WCHAR *in, int bQuote, StrBuf *out) {
    sbClear(out);
    if (!in || !strContains(in, L"%")) { sbAppend(out, in ? in : L""); return; }
    WCHAR qfile[PATHBUF], qout[PATHBUF];
    if (bQuote) {
        quoteString(g_app.file, qfile, PATHBUF, 0);
        quoteString(g_app.outdir, qout, PATHBUF, 0);
    } else {
        strCopy(qfile, PATHBUF, g_app.file);
        strCopy(qout, PATHBUF, g_app.outdir);
    }
    WCHAR buf[PATHBUF * 2];
    strCopy(buf, COUNT_OF(buf), in);

    struct { const WCHAR *ph; const WCHAR *val; } reps[] = {
        { L"%filename%", g_app.filename },
        { L"%fileext%", g_app.fileext },
        { L"%filedir%", g_app.filedir },
        { L"%file%", qfile },
        { L"%outdir%", qout },
    };
    for (size_t r = 0; r < COUNT_OF(reps); ++r) {
        WCHAR *p = buf;
        size_t fl = wcslen(reps[r].ph);
        while ((p = wcsstr(p, reps[r].ph)) != NULL) {
            size_t rl = wcslen(reps[r].val);
            size_t tail = wcslen(p + fl);
            if ((size_t)(p - buf) + rl + tail + 1 >= COUNT_OF(buf)) break;
            memmove(p + rl, p + fl, (tail + 1) * sizeof(WCHAR));
            memcpy(p, reps[r].val, rl * sizeof(WCHAR));
            p += rl;
        }
    }
    /* translate remaining %TERM% placeholders */
    WCHAR *p = buf;
    while ((p = wcschr(p, L'%')) != NULL) {
        WCHAR *e = wcschr(p + 1, L'%');
        if (!e) break;
        WCHAR key[128];
        size_t len = (size_t)(e - p - 1);
        if (len == 0 || len >= COUNT_OF(key) || memchr(p + 1, L' ', len * sizeof(WCHAR))) { p++; continue; }
        memcpy(key, p + 1, len * sizeof(WCHAR));
        key[len] = 0;
        const WCHAR *tr = langGet(key);
        size_t rl = wcslen(tr);
        size_t tail = wcslen(e + 1);
        if ((size_t)(p - buf) + rl + tail + 1 < COUNT_OF(buf)) {
            memmove(p + rl, e + 1, (tail + 1) * sizeof(WCHAR));
            memcpy(p, tr, rl * sizeof(WCHAR));
            p += rl;
        } else p++;
    }
    sbAppend(out, buf);
}

static const WCHAR *iniGetVal(WCHAR **keys, WCHAR **vals, int n, const WCHAR *key, const WCHAR *def) {
    for (int i = 0; i < n; ++i) if (strEqI(keys[i], key)) return vals[i];
    return def;
}

void pluginExtract(const WCHAR *sPlugin, const WCHAR *tempoutdir) {
    Cout(L"Starting custom %s extraction", sPlugin);
    WCHAR pluginFile[PATHBUF];
    pathJoin(pluginFile, PATHBUF, g_app.userDefDir, sPlugin);
    strCat(pluginFile, PATHBUF, L".ini");
    if (!pathExists(pluginFile)) {
        pathJoin(pluginFile, PATHBUF, g_app.defdir, sPlugin);
        strCat(pluginFile, PATHBUF, L".ini");
        if (!pathExists(pluginFile)) terminateApp(USTATUS_MISSINGDEF, pluginFile, sPlugin, NULL);
    }

    WCHAR **keys = NULL, **vals = NULL;
    int n = 0;
    iniReadSection(pluginFile, L"Plugin", &keys, &vals, &n);

    const WCHAR *sBinary = iniGetVal(keys, vals, n, L"executable", sPlugin);
    hasPlugin(sBinary, 0);

    const WCHAR *reqNet = iniGetVal(keys, vals, n, L"requireNetFramework", L"0");
    if (wcstod(reqNet, NULL) > 0) hasNetFramework(reqNet, 1);

    const WCHAR *display = iniGetVal(keys, vals, n, L"display", sPlugin);
    StrBuf disp;
    sbInit(&disp);
    if (!g_app.bOptNoStatusBox) {
        replacePlaceholders(display, 1, &disp);
        WCHAR msg[PATHBUF + 64];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s", langGet(L"EXTRACTING"), sbStr(&disp));
        showTrayMessageBox(msg);
    }

    const WCHAR *sParameters = iniGetVal(keys, vals, n, L"parameters", L"");
    const WCHAR *sWorkingDir = iniGetVal(keys, vals, n, L"workingdir", L"");
    int bRunInTempDir = _wtoi(iniGetVal(keys, vals, n, L"runInTempOutdir", L"0")) == 1;
    int showFlag = _wtoi(iniGetVal(keys, vals, n, L"hide", L"0")) == 1 ? SW_HIDE : SW_MINIMIZE;
    int bUseCmd = _wtoi(iniGetVal(keys, vals, n, L"useCmd", L"1")) == 1;
    int bUseTee = _wtoi(iniGetVal(keys, vals, n, L"log", L"1")) == 1;
    int bPattern = _wtoi(iniGetVal(keys, vals, n, L"patternSearch", L"0")) == 1;
    int bInitialShow = _wtoi(iniGetVal(keys, vals, n, L"initialShow", L"1")) == 1;

    WCHAR wd[PATHBUF];
    if (!sWorkingDir[0]) strCopy(wd, PATHBUF, g_app.outdir);
    else {
        WCHAR tmp[PATHBUF];
        strCopy(tmp, COUNT_OF(tmp), sWorkingDir);
        /* %tempoutdir% substitution */
        StrBuf wdb;
        sbInit(&wdb);
        const WCHAR *p = tmp;
        const WCHAR *hit;
        while ((hit = wcsstr(p, L"%tempoutdir%")) != NULL) {
            sbAppendN(&wdb, p, (size_t)(hit - p));
            sbAppend(&wdb, tempoutdir);
            p = hit + 12;
        }
        sbAppend(&wdb, p);
        StrBuf wd2;
        sbInit(&wd2);
        replacePlaceholders(sbStr(&wdb), 1, &wd2);
        strCopy(wd, PATHBUF, sbStr(&wd2));
        sbFree(&wdb);
        sbFree(&wd2);
    }

    StrBuf params;
    sbInit(&params);
    replacePlaceholders(sParameters, 1, &params);

    StrBuf full;
    sbInit(&full);
    if (strContainsI(sBinary, g_app.bindir) || strContainsI(sBinary, g_app.archdir)) sbAppendFmt(&full, L"\"%s\"", sBinary);
    else sbAppend(&full, sBinary);
    sbAppend(&full, L" ");
    sbAppend(&full, sbStr(&params));

    if (bRunInTempDir)
        runInTempOutdir(tempoutdir, sbStr(&full), wd, showFlag, bUseCmd, bUseTee, bPattern, bInitialShow);
    else
        runSimple(sbStr(&full), wd, showFlag, bUseCmd, bUseTee, bPattern, bInitialShow);

    sbFree(&params);
    sbFree(&full);
    sbFree(&disp);

    const WCHAR *sCleanup = iniGetVal(keys, vals, n, L"cleanup", L"");
    if (sCleanup[0]) {
        WCHAR *copy = _wcsdup(sCleanup);
        WCHAR *items[64];
        int cnt = 0;
        WCHAR *ctx = NULL;
        WCHAR *tok = wcstok(copy, L"|", &ctx);
        while (tok && cnt < 64) { items[cnt++] = tok; tok = wcstok(NULL, L"|", &ctx); }
        cleanupFiles((const WCHAR *const *)items, cnt, g_app.iCleanup, NULL);
        free(copy);
    }
    iniFreeSection(keys, vals, n);
}

/* ================================================================ */
/* Disk image extraction                                             */
/* ================================================================ */
int extractDiskImageImpl(const WCHAR *arctype, const WCHAR *arcdisp, const WCHAR *additionalParams) {
    Cout(L"Extracting disk image");
    extract(arctype, arcdisp, additionalParams, 1, 0);

    WCHAR sFile[PATHBUF];
    if (!fileSearchFirstMultiExt(g_app.outdir, g_app.filename, L"iso;cue;bin;mdf;mds;ccd;nrg;img", sFile, PATHBUF)) {
        Cout(L"The disk image was extracted directly, no conversion necessary");
        terminateApp(USTATUS_SUCCESS, g_app.filenamefull, arctype, arcdisp);
    }
    Cout(L"Extracting converted disk image %s", sFile);
    {
        WCHAR msg[256];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s Disk Image (Stage 2)", langGet(L"EXTRACTING"), arctype);
        showTrayMessageBox(msg);
    }
    strCopy(g_app.file, PATHBUF, sFile);
    if (checkIso(1, 1) || check7z(L"Disk Image", 0, 1, 1)) {
        fileDeleteRetry(sFile, 0);
    } else {
        addWarning(langGet(L"WARN_CONVERSION_FAILED"));
    }
    terminateApp(USTATUS_SUCCESS, g_app.filenamefull, arctype, arcdisp);
    return 1;
}

/* ================================================================ */
/* Main extraction dispatcher                                        */
/* ================================================================ */
int extractImpl(const WCHAR *arctype, const WCHAR *arcdisp, const WCHAR *additionalParams, int returnSuccess, int returnFail) {
    g_app.success = RESULT_UNKNOWN;
    Cout(L"Starting %s extraction", arctype);
    int noDisplay = (arcdisp == DISP_NONE);
    if (arcdisp && !noDisplay && arcdisp[0]) Cout(L"File type is: %s", arcdisp);

    WCHAR disp[PATHBUF];
    if (noDisplay || !arcdisp || !arcdisp[0]) _snwprintf(disp, COUNT_OF(disp), L".%s %s", g_app.fileext, langGet(L"TERM_FILE"));
    else strCopy(disp, COUNT_OF(disp), arcdisp);
    if (!noDisplay) {
        WCHAR msg[PATHBUF + 64];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s", langGet(L"EXTRACTING"), disp);
        showTrayMessageBox(msg);
    }

    size_t ol = wcslen(g_app.outdir);
    if (ol && g_app.outdir[ol - 1] == L'\\') g_app.outdir[ol - 1] = 0;

    createOutdir();
    hasFreeSpace(g_app.outdir, 2);
    dirGetSize(g_app.outdir, &g_app.initdirsize);
    WCHAR tempoutdir[PATHBUF];
    tempDirName(g_app.outdir, 7, tempoutdir, PATHBUF);
    StrBuf sFileType;
    sbInit(&sFileType);
    filetypeGet(0, 0, &sFileType);
    const WCHAR *ftype = sbStr(&sFileType);

    StrBuf sb;
    sbInit(&sb);
    WCHAR sPath[PATHBUF];

    if (strEqI(arctype, TYPE_7Z)) {
        archCmd(&sb, L"7z.exe", L" l -p -slt \"%s\"", g_app.file);
        WCHAR protCmd[PATHBUF * 4];
        strCopy(protCmd, COUNT_OF(protCmd), sbStr(&sb));
        sbClear(&sb);
        archCmd(&sb, L"7z.exe", L" t -p\"%%PASSWORD%%\" \"%s\"", g_app.file);
        WCHAR testCmd[PATHBUF * 4];
        strCopy(testCmd, COUNT_OF(testCmd), sbStr(&sb));
        WCHAR *pw = findArchivePassword(protCmd, testCmd, L"Encrypted = +", L"Wrong password?", 0, L"Everything is Ok");
        sbClear(&sb);
        if (pw) {
            archCmd(&sb, L"7z.exe", L" x -p\"%s\" \"%s\"", pw, g_app.file);
            free(pw);
        } else {
            archCmd(&sb, L"7z.exe", L" x \"%s\"", g_app.file);
        }
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);

        WCHAR textPath[PATHBUF];
        _snwprintf(textPath, PATHBUF, L"%s\\.text", g_app.outdir);
        if (pathExists(textPath)) {
            g_app.success = RESULT_FAILED;
        } else if (HAS(ftype, L"RPM Linux Package")) {
            WCHAR cpio[PATHBUF];
            _snwprintf(cpio, PATHBUF, L"%s\\%s.cpio", g_app.outdir, g_app.filename);
            if (pathExists(cpio)) {
                sbClear(&sb);
                archCmd(&sb, L"7z.exe", L" x \"%s\"", cpio);
                runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
                fileDeleteRetry(cpio, 0);
            }
        } else if (HAS(ftype, L"Debian Linux Package")) {
            WCHAR tar[PATHBUF];
            _snwprintf(tar, PATHBUF, L"%s\\data.tar", g_app.outdir);
            if (pathExists(tar)) {
                sbClear(&sb);
                archCmd(&sb, L"7z.exe", L" x \"%s\"", tar);
                runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
                fileDeleteRetry(tar, 0);
            }
        } else if (additionalParams && (strEqI(additionalParams, L"bz2") || strEqI(additionalParams, L"gz") ||
                   strEqI(additionalParams, L"xz") || strEqI(additionalParams, L"Z"))) {
            WCHAR inner[PATHBUF];
            _snwprintf(inner, PATHBUF, L"%s\\%s", g_app.outdir, g_app.filename);
            if (pathExists(inner)) {
                StrBuf tridRes;
                sbInit(&tridRes);
                tridLibAnalyseSimple(inner, &tridRes);
                int isTar = strContains(sbStr(&tridRes), L"Tape ARchive") ||
                            (wcslen(inner) > 3 && strEqI(inner + wcslen(inner) - 3, L"tar"));
                sbFree(&tridRes);
                if (isTar) {
                    sbClear(&sb);
                    archCmd(&sb, L"7z.exe", L" x \"%s\"", inner);
                    runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
                    fileDeleteRetry(inner, 0);
                }
            }
        }
    }
    else if (strEqI(arctype, TYPE_ACE)) {
        binCmd(&sb, L"acefile.exe", L" -x -v -d \"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
        if (g_app.success == RESULT_FAILED) check7z(disp, 0, 0, 0);
    }
    else if (strEqI(arctype, TYPE_ACTUAL)) {
        ensureDir(tempoutdir);
        sbClear(&sb);
        binCmd(&sb, L"unzip.exe", L" \"%s\"", g_app.file);
        runSimple(sbStr(&sb), tempoutdir, SW_MINIMIZE, 1, 1, 1, 1);
        /* rename files based on aisetup.ini is skipped (needs section parse) */
        WCHAR aisetup[PATHBUF];
        pathJoin(aisetup, PATHBUF, tempoutdir, L"aisetup.ini");
        if (pathExists(aisetup)) {
            WCHAR **keys = NULL, **vals = NULL;
            int n = 0;
            iniReadSection(aisetup, L"Files", &keys, &vals, &n);
            int ok7z = extract(TYPE_7Z, DISP_NONE, NULL, 1, 1);
            if (!ok7z) {
                Cout(L"Failed to extract files");
                g_app.success = RESULT_FAILED;
            } else {
                for (int i = 0; i < n; ++i) {
                    WCHAR src[PATHBUF], dst[PATHBUF];
                    pathJoin(src, PATHBUF, g_app.outdir, keys[i]);
                    WCHAR destName[PATHBUF];
                    strCopy(destName, PATHBUF, vals[i]);
                    for (WCHAR *p = destName; *p; ++p) {
                        if (*p == L'<') *p = L'[';
                        else if (*p == L'>') *p = L']';
                        else if (*p == L'?') { *p = 0; break; }
                    }
                    pathJoin(dst, PATHBUF, g_app.outdir, destName);
                    Cout(L"Renaming %s to %s", src, dst);
                    movePath(src, dst, 1, 0);
                }
            }
            iniFreeSection(keys, vals, n);
        }
        cleanupFiles((const WCHAR *const[]){ L"*" }, 1, g_app.iCleanup, NULL);
    }
    else if (strEqI(arctype, TYPE_AI)) {
        WCHAR args[PATHBUF];
        _snwprintf(args, COUNT_OF(args), L" /extract:\"%s\"", g_app.outdir);
        StrBuf we;
        sbInit(&we);
        WCHAR full[PATHBUF];
        _snwprintf(full, COUNT_OF(full), L"%s%s", g_app.file, args);
        warnExecute(full, &we);
        ShellExecuteW(NULL, L"open", g_app.file, args, g_app.outdir, SW_SHOW);
        sbFree(&we);
    }
    else if (strEqI(arctype, TYPE_AUDIO)) {
        if (hasFFMPEG()) {
            archCmd(&sb, L"ffmpeg.exe", L" -i \"%s\" \"%s.wav\"", g_app.file, getFileName());
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
        }
    }
    else if (strEqI(arctype, TYPE_BCM)) {
        archCmd(&sb, L"bcm.exe", L" -d \"%s\" \"%s\\%s\"", g_app.file, g_app.outdir, getFileName());
        runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 0, 1);
    }
    else if (strEqI(arctype, TYPE_CAB)) {
        if (HAS(ftype, L"Type 1")) {
            StrBuf we;
            sbInit(&we);
            WCHAR args[PATHBUF];
            _snwprintf(args, COUNT_OF(args), L" /q /x:\"%s\"", g_app.outdir);
            warnExecute(g_app.file, &we);
            ShellExecuteW(NULL, L"open", g_app.file, args, g_app.outdir, SW_SHOW);
            sbFree(&we);
        } else {
            check7z(disp, 0, 0, 0);
            if (hasPlugin(L"expand.exe", 1)) {
                WCHAR expand[PATHBUF];
                GetSystemDirectoryW(expand, PATHBUF);
                pathJoin(expand, PATHBUF, expand, L"expand.exe");
                sbClear(&sb);
                sbAppendFmt(&sb, L"\"%s\" -F:* \"%s\" \"%s\"", expand, g_app.file, g_app.outdir);
                runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 0, 1);
            }
        }
    }
    else if (strEqI(arctype, TYPE_CHD)) {
        archCmd(&sb, L"chdman.exe", L" extracthd -i \"%s\" -o \"%s\\%s.img\"", g_app.file, g_app.outdir, g_app.filename);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_CHM)) {
        sbClear(&sb);
        archCmd(&sb, L"7z.exe", L" x \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
        cleanupFiles((const WCHAR *const[]){ L"#*", L"$*" }, 2, g_app.iCleanup, NULL);
    }
    else if (strEqI(arctype, TYPE_CI)) {
        if (hasPlugin(L"ci-extractor.exe", 0)) {
            WCHAR tempFile[PATHBUF], content[PATHBUF * 2];
            GetTempPathW(PATHBUF, tempFile);
            pathJoin(tempFile, PATHBUF, tempFile, L"ci.txt");
            _snwprintf(content, COUNT_OF(content), L"1\n%s\n%s\n3\n1", g_app.file, g_app.outdir);
            writeFileAll(tempFile, content, wcslen(content) * sizeof(WCHAR));
            sbClear(&sb);
            binCmd(&sb, L"ci-extractor.exe", L" \"%s\"", tempFile);
            runSimple(sbStr(&sb), g_app.outdir, SW_SHOW, 0, 1, 1, 1);
            fileDeleteRetry(tempFile, 0);
        }
    }
    else if (strEqI(arctype, TYPE_CIC)) {
        if (hasNetFramework(L"4.5", 1)) {
            sbClear(&sb);
            binCmd(&sb, L"cicdec.exe", L" -db \"%s\" \"%s\"", g_app.file, g_app.outdir);
            runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 1, 1);
            cleanupFiles((const WCHAR *const[]){ L"Block 0x*.bin" }, 1, g_app.iCleanup, NULL);
        }
    }
    else if (strEqI(arctype, TYPE_CTAR)) {
        StrBuf oldFiles;
        sbInit(&oldFiles);
        returnFiles(g_app.outdir, &oldFiles);
        sbClear(&sb);
        archCmd(&sb, L"7z.exe", L" x \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);

        WCHAR pattern[PATHBUF];
        pathJoin(pattern, PATHBUF, g_app.outdir, L"*");
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                if (strContains(sbStr(&oldFiles), fd.cFileName)) continue;
                WCHAR f[PATHBUF];
                pathJoin(f, PATHBUF, g_app.outdir, fd.cFileName);
                sbClear(&sb);
                archCmd(&sb, L"7z.exe", L" l \"%s\"", f);
                WCHAR *ret = fetchStdout(sbStr(&sb), g_app.outdir, SW_HIDE, 0, 0, 0, 0);
                int isArchive = ret && strContains(ret, L"Listing archive:");
                free(ret);
                if (!isArchive) continue;
                sbClear(&sb);
                archCmd(&sb, L"7z.exe", L" x \"%s\"", f);
                runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
                fileDeleteRetry(f, 0);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        sbFree(&oldFiles);
    }
    else if (strEqI(arctype, TYPE_DGCA)) {
        if (hasPlugin(L"dgcac.exe", 0)) {
            binCmd(&sb, L"dgcac.exe", L" e \"%s\"", g_app.file);
            WCHAR protCmd[PATHBUF * 4];
            strCopy(protCmd, COUNT_OF(protCmd), sbStr(&sb));
            sbClear(&sb);
            binCmd(&sb, L"dgcac.exe", L" l -p%%PASSWORD%% \"%s\"", g_app.file);
            WCHAR testCmd[PATHBUF * 4];
            strCopy(testCmd, COUNT_OF(testCmd), sbStr(&sb));
            WCHAR *pw = findArchivePassword(protCmd, testCmd, L"Archive encrypted.", NULL, -2, L"-------------------------");
            sbClear(&sb);
            if (pw) binCmd(&sb, L"dgcac.exe", L" e -p%s \"%s\" \"%s\"", pw, g_app.file, g_app.outdir);
            else binCmd(&sb, L"dgcac.exe", L" e \"%s\" \"%s\"", g_app.file, g_app.outdir);
            free(pw);
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 0, 0);
        }
    }
    else if (strEqI(arctype, TYPE_DAA)) {
        showTrayMessageBox(L"Extracting DAA Disk Image (Stage 1)");
        _snwprintf(sPath, PATHBUF, L"%s\\%s.iso", g_app.outdir, g_app.filename);
        binCmd(&sb, L"daa2iso.exe", L" \"%s\" \"%s\"", g_app.file, sPath);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_DCP)) {
        if (hasPlugin(L"dcp_unpacker.exe", 0)) {
            binCmd(&sb, L"dcp_unpacker.exe", L" \"%s\"", g_app.file);
            runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
        }
    }
    else if (strEqI(arctype, TYPE_EI)) {
        StrBuf we;
        sbInit(&we);
        WCHAR args[PATHBUF];
        _snwprintf(args, COUNT_OF(args), L" /batch /no-reg /no-postinstall /dest \"%s\"", g_app.outdir);
        warnExecute(g_app.file, &we);
        ShellExecuteW(NULL, L"open", g_app.file, args, g_app.outdir, SW_SHOW);
        sbFree(&we);
    }
    else if (strEqI(arctype, TYPE_ENIGMA)) {
        sbClear(&sb);
        binCmd(&sb, L"EnigmaVBUnpacker.exe", L" /nogui \"%s\"", g_app.file);
        runInTempOutdir(tempoutdir, sbStr(&sb), tempoutdir, SW_HIDE, 1, 0, 0);
        WCHAR src[PATHBUF], dst[PATHBUF];
        _snwprintf(src, PATHBUF, L"%s\\%s_unpacked.exe", g_app.outdir, g_app.filename);
        _snwprintf(dst, PATHBUF, L"%s\\%s_%s.exe", g_app.outdir, getFileName(), langGet(L"TERM_UNPACKED"));
        movePath(src, dst, 0, 0);
        WCHAR logPath[PATHBUF];
        _snwprintf(logPath, PATHBUF, L"%s\\!unpacker.log", g_app.outdir);
        WCHAR *logText = readTextFileW(logPath);
        if (logText) {
            Cout(L"%s", logText);
            evaluateLog(logText);
            free(logText);
        }
        fileDeleteRetry(logPath, 0);
    }
    else if (strEqI(arctype, TYPE_FEAD)) {
        StrBuf we;
        sbInit(&we);
        WCHAR args[PATHBUF];
        _snwprintf(args, COUNT_OF(args), L" /s -nos_ne -nos_o\"%s\\\"", tempoutdir);
        warnExecute(g_app.file, &we);
        ShellExecuteW(NULL, L"open", g_app.file, args, g_app.filedir, SW_SHOW);
        sbFree(&we);
        moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 1);
    }
    else if (strEqI(arctype, TYPE_FORGE)) {
        ensureDir(tempoutdir);
        WCHAR savedOut[PATHBUF];
        strCopy(savedOut, PATHBUF, g_app.outdir);
        strCopy(g_app.outdir, PATHBUF, tempoutdir);
        extract(TYPE_7Z, DISP_NONE, NULL, 1, 0);
        strCopy(g_app.outdir, PATHBUF, savedOut);
        showTrayMessageBox(langGet(L"RENAMING_FILES"));
        renameBase64PathNames(tempoutdir);
        moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 1);
    }
    else if (strEqI(arctype, TYPE_FREEARC)) {
        binCmd(&sb, L"unarc.exe", L" x -dp\"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 0, 0);
    }
    else if (strEqI(arctype, TYPE_FSB)) {
        binCmd(&sb, L"fsbext.exe", L" -o -1 -A -d \"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 0, 1);
        cleanupFiles((const WCHAR *const[]){ L"*.ogg" }, 1, g_app.iCleanup, NULL);
    }
    else if (strEqI(arctype, TYPE_GARBRO)) {
        binCmd(&sb, L"GARbro\\GARbro.Console.exe", L" x -ocu -if png -o \"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_HLP)) {
        binCmd(&sb, L"helpdeco.exe", L" \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_INNO)) {
        sbClear(&sb);
        binCmd(&sb, L"innounp.exe", L" -x -m -a \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);

        WCHAR appDir[PATHBUF];
        _snwprintf(appDir, PATHBUF, L"%s\\{app}", g_app.outdir);
        cleanupFiles((const WCHAR *const[]){ L"embedded", L"{tmp}", L"{commonappdata}", L"{cf}", L"{cf32}",
                                              L"{group}", L"{{userappdata}}", L"{{userdocs}}" }, 8, g_app.iCleanup, NULL);
        moveFiles(appDir, g_app.outdir, 1, L"", 1, 1);
        cleanupFiles((const WCHAR *const[]){ L"install_script.iss", L"setup.iss" }, 2, g_app.iCleanup, NULL);

        if (g_app.success == RESULT_FAILED) {
            sbClear(&sb);
            binCmd(&sb, L"innoextract.exe", L" -e --progress=1 --collisions rename -d \"%s\" \"%s\"", g_app.outdir, g_app.file);
            runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
            cleanupFiles((const WCHAR *const[]){ L"embedded", L"tmp", L"commonappdata", L"cf", L"cf32", L"group", L"userappdata", L"userdocs" }, 8, g_app.iCleanup, NULL);
            moveFiles(appDir, g_app.outdir, 1, L"", 1, 1);
        }
    }
    else if (strEqI(arctype, TYPE_ISCAB)) {
        WCHAR unixPath[PATHBUF];
        strCopy(unixPath, PATHBUF, g_app.file);
        for (WCHAR *p = unixPath; *p; ++p) if (*p == L'\\') *p = L'/';
        binCmd(&sb, L"unshield.exe", L" -D 2 -d \"%s\" x \"%s\"", g_app.outdir, unixPath);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
        cleanupFiles((const WCHAR *const[]){ L"_Engine_*", L"_Support_*" }, 2, g_app.iCleanup, NULL);
    }
    else if (strEqI(arctype, TYPE_ISCRIPT)) {
        if (!extract(TYPE_QBMS, disp, L"TotalObserver.wcx", 0, 1)) {
            g_app.success = RESULT_UNKNOWN;
            WCHAR args[PATHBUF];
            _snwprintf(args, COUNT_OF(args), L" /extract_all:\"%s\"", g_app.outdir);
            StrBuf we;
            sbInit(&we);
            warnExecute(g_app.file, &we);
            ShellExecuteW(NULL, L"open", g_app.file, args, g_app.outdir, SW_SHOW);
            sbFree(&we);
        }
    }
    else if (strEqI(arctype, TYPE_ISEXE)) {
        checkTotalObserver(disp);
        checkInstallShieldCab();
    }
    else if (strEqI(arctype, TYPE_ISZ)) {
        showTrayMessageBox(L"Extracting ISZ Disk Image (Stage 1)");
        binCmd(&sb, L"unisz.exe", L" \"%s\"", g_app.file);
        runInTempOutdir(tempoutdir, sbStr(&sb), tempoutdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_KGB)) {
        binCmd(&sb, L"kgb\\kgb2_console.exe", L" \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 0, 0, 1);
    }
    else if (strEqI(arctype, TYPE_LZ)) {
        binCmd(&sb, L"lzip.exe", L" -d -k -v -v \"%s\"", g_app.file);
        runInTempOutdir(tempoutdir, sbStr(&sb), tempoutdir, SW_SHOW, 1, 1, 0, 1);
    }
    else if (strEqI(arctype, TYPE_LZO)) {
        binCmd(&sb, L"lzop.exe", L" -d -p\"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_LZX)) {
        binCmd(&sb, L"unlzx.exe", L" -x \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_MOLE)) {
        binCmd(&sb, L"demoleition.exe", L" /nogui \"%s\"", g_app.file);
        runInTempOutdir(tempoutdir, sbStr(&sb), g_app.outdir, SW_HIDE, 1, 0, 0);
        WCHAR unpacked[PATHBUF], dest[PATHBUF];
        _snwprintf(unpacked, PATHBUF, L"%s\\%s_unpacked.exe", g_app.outdir, g_app.filename);
        if (pathExists(unpacked)) {
            _snwprintf(dest, PATHBUF, L"%s\\%s_%s.exe", g_app.outdir, getFileName(), langGet(L"TERM_UNPACKED"));
            movePath(unpacked, dest, 0, 0);
        }
        _snwprintf(unpacked, PATHBUF, L"%s\\_extracted", g_app.outdir);
        if (pathExists(unpacked)) moveFiles(unpacked, g_app.outdir, 0, L"", 1, 1);
        WCHAR logPath[PATHBUF];
        _snwprintf(logPath, PATHBUF, L"%s\\!unpacker.log", g_app.outdir);
        WCHAR *logText = readTextFileW(logPath);
        if (logText) {
            Cout(L"%s", logText);
            if (strContains(logText, L"[x] Not a Molebox or unknown version")) g_app.success = RESULT_FAILED;
            else if (strContains(logText, L"[i] Finished! Have a nice day!")) g_app.success = RESULT_SUCCESS;
            free(logText);
        }
        fileDeleteRetry(logPath, 0);
    }
    else if (strEqI(arctype, TYPE_MSCF)) {
        extract(TYPE_7Z, DISP_NONE, NULL, 0, 1);
    }
    else if (strEqI(arctype, TYPE_MSI)) {
        if (checkLessmsi()) {
            binCmd(&sb, L"lessmsi\\lessmsi.exe", L" x \"%s\" \"%s\"", g_app.file, g_app.outdir);
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
            WCHAR srcDir[PATHBUF];
            _snwprintf(srcDir, PATHBUF, L"%s\\SourceDir", g_app.outdir);
            moveFiles(srcDir, g_app.outdir, 0, L"", 1, 0);
        } else {
            const WCHAR *options[] = { L"jsMSI Unpacker", L"MsiX", L"MSI TC Packer", L"Administrative install" };
            int choice = guiMethodSelect(L"MSI Installer", options, 4, disp);
            if (choice > 0) {
                const WCHAR *ch = options[choice - 1];
                if (strEqI(ch, L"jsMSI Unpacker")) {
                    binCmd(&sb, L"jsMSIx.exe", L" \"%s\"|\"%s\"", g_app.file, g_app.outdir);
                    runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 1, 1);
                    WCHAR logf[PATHBUF];
                    _snwprintf(logf, PATHBUF, L"%s\\MSI Unpack.log", g_app.outdir);
                    WCHAR *l = readTextFileW(logf);
                    if (l) { Cout(L"%s", l); free(l); }
                    fileDeleteRetry(logf, 0);
                    cleanupFiles((const WCHAR *const[]){ L"*.cab" }, 1, g_app.iCleanup, NULL);
                } else if (strEqI(ch, L"MsiX")) {
                    binCmd(&sb, L"MsiX.exe", L" \"%s\" /out \"%s\" %s", g_app.file, g_app.outdir, g_app.appendext ? L"/ext" : L"");
                    runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
                } else if (strEqI(ch, L"MSI TC Packer")) {
                    ensureDir(tempoutdir);
                    binCmd(&sb, L"quickbms.exe", L" \"%smsi.wcx\" \"%s\" \"%s\"", g_app.bindir, g_app.file, tempoutdir);
                    runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 0, 1, 1);
                    if (g_app.appendext) appendExtensions(tempoutdir);
                    moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 0);
                } else if (strEqI(ch, L"Administrative install")) {
                    WCHAR args[PATHBUF];
                    _snwprintf(args, COUNT_OF(args), L" /a \"%s\" /qb TARGETDIR=\"%s\"", g_app.file, g_app.outdir);
                    StrBuf we;
                    sbInit(&we);
                    warnExecute(g_app.file, &we);
                    ShellExecuteW(NULL, L"open", L"msiexec.exe", args, g_app.filedir, SW_SHOW);
                    sbFree(&we);
                }
            }
        }
    }
    else if (strEqI(arctype, TYPE_MSM)) {
        binCmd(&sb, L"MsiX.exe", L" \"%s\" /out \"%s\" %s", g_app.file, g_app.outdir, g_app.appendext ? L"/ext" : L"");
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_MSP)) {
        const WCHAR *options[] = { L"7-Zip", L"MSI TC Packer", L"MsiX" };
        int choice = guiMethodSelect(L"MSP Package", options, 3, disp);
        if (choice > 0) {
            const WCHAR *ch = options[choice - 1];
            if (strEqI(ch, L"7-Zip")) {
                ensureDir(tempoutdir);
                archCmd(&sb, L"7z.exe", L" x \"%s\"", g_app.file);
                runSimple(sbStr(&sb), tempoutdir, SW_HIDE, 1, 1, 1, 1);
                if (g_app.appendext) appendExtensions(tempoutdir);
                moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 0);
            } else if (strEqI(ch, L"MSI TC Packer")) {
                extract(TYPE_QBMS, disp, L"msi.wcx", 0, 0);
            } else {
                binCmd(&sb, L"MsiX.exe", L" \"%s\" /out \"%s\" /ext", g_app.file, g_app.outdir);
                runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
            }
        }
    }
    else if (strEqI(arctype, TYPE_MSU)) {
        ensureDir(tempoutdir);
        WCHAR expand[PATHBUF], sysdir[PATHBUF];
        GetSystemDirectoryW(sysdir, PATHBUF);
        pathJoin(expand, PATHBUF, sysdir, L"expand.exe");
        sbClear(&sb);
        sbAppendFmt(&sb, L"\"%s\" -F:* \"%s\" \"%s\"", expand, g_app.file, tempoutdir);
        runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 0, 1);
        WCHAR patchDir[PATHBUF], cab[PATHBUF];
        _snwprintf(patchDir, PATHBUF, L"%s\\Patch\\", g_app.outdir);
        moveFiles(tempoutdir, patchDir, 0, L"", 1, 0);
        WCHAR cand[PATHBUF];
        _snwprintf(cand, PATHBUF, L"%s\\%s.cab", patchDir, g_app.filename);
        if (pathExists(cand)) strCopy(cab, PATHBUF, cand);
        else if (!fileSearchFirst(patchDir, L"*.cab", cab, PATHBUF)) { g_app.success = RESULT_FAILED; cab[0] = 0; }
        if (cab[0]) {
            Cout(L"Extracting contained cab %s", cab);
            sbClear(&sb);
            sbAppendFmt(&sb, L"\"%s\" -F:* \"%s\" \"%s\"", expand, cab, tempoutdir);
            runSimple(sbStr(&sb), g_app.filedir, SW_HIDE, 1, 1, 0, 1);
            cleanupFiles((const WCHAR *const[]){ L"*" }, 1, g_app.iCleanup, tempoutdir);
        }
    }
    else if (strEqI(arctype, TYPE_NBH)) {
        binCmd(&sb, L"NBHextract.exe", L" \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_NSIS)) {
        archCmd(&sb, L"7z.exe", L" x -aou \"%s\"", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
        if (g_app.success == RESULT_FAILED) checkIE();
        cleanupFiles((const WCHAR *const[]){ L"[NSIS].nsi", L"[LICENSE].*", L"$PLUGINSDIR", L"$TEMP", L"uninstall.exe", L"[LICENSE]" }, 6, g_app.iCleanup, NULL);
        checkBin();
    }
    else if (strEqI(arctype, TYPE_PDF)) {
        WCHAR tmpCmd[PATHBUF * 2];
        _snwprintf(tmpCmd, COUNT_OF(tmpCmd), L"pdfdetach.exe -saveall \"%s\"", g_app.file);
        runSimple(tmpCmd, g_app.outdir, SW_HIDE, 1, 1, 0, 0);
        _snwprintf(tmpCmd, COUNT_OF(tmpCmd), L"pdftohtml.exe \"%s\" \"%s\\%s-HTML\"", g_app.file, g_app.outdir, g_app.filename);
        runSimple(tmpCmd, g_app.outdir, SW_HIDE, 1, 1, 0, 0);
        _snwprintf(tmpCmd, COUNT_OF(tmpCmd), L"pdftopng.exe \"%s\" \"%s\\%s-%s\"", g_app.file, g_app.outdir, g_app.filename, langGet(L"TERM_PAGE"));
        runSimple(tmpCmd, g_app.outdir, SW_HIDE, 1, 1, 0, 0);
        _snwprintf(tmpCmd, COUNT_OF(tmpCmd), L"pdftotext.exe \"%s\" \"%s\\%s.txt\"", g_app.file, g_app.outdir, g_app.filename);
        runSimple(tmpCmd, g_app.outdir, SW_HIDE, 1, 1, 0, 0);
    }
    else if (strEqI(arctype, TYPE_PEA)) {
        ensureDir(tempoutdir);
        WCHAR tmpCmd[PATHBUF * 2];
        _snwprintf(tmpCmd, COUNT_OF(tmpCmd), L"pea.exe UNPEA \"%s\" \"%s\" RESETDATE SETATTR EXTRACT2DIR INTERACTIVE", g_app.file, tempoutdir);
        runSimple(tmpCmd, g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
        moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 0);
    }
    else if (strEqI(arctype, TYPE_QBMS)) {
        WCHAR plugin[PATHBUF];
        if (additionalParams && additionalParams[0]) pathJoin(plugin, PATHBUF, g_app.bindir, additionalParams);
        else pathJoin(plugin, PATHBUF, g_app.outdir, L"BMS.bms");
        binCmd(&sb, L"quickbms.exe", L" -K \"%s\" \"%s\" \"%s\"", plugin, g_app.file, g_app.outdir);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 0, 1, 1);
        if (additionalParams && strEqI(additionalParams, L"InstExpl.wcx")) {
            cleanupFiles((const WCHAR *const[]){ L"[NSIS].nsi", L"[LICENSE].*", L"$PLUGINSDIR", L"$TEMP", L"uninstall.exe", L"[LICENSE]" }, 6, g_app.iCleanup, NULL);
        }
    }
    else if (strEqI(arctype, TYPE_RAI)) {
        ensureDir(tempoutdir);
        WCHAR tmpExe[PATHBUF];
        _snwprintf(tmpExe, PATHBUF, L"%s%s_%s.exe", tempoutdir, g_app.filename, langGet(L"TERM_UNPACKED"));
        binCmd(&sb, L"RAIU.EXE", L" \"%s\" \"%s\"", g_app.file, tmpExe);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
        strCopy(g_app.file, PATHBUF, tmpExe);
        extract(TYPE_INNO, disp, NULL, 1, 0);
    }
    else if (strEqI(arctype, TYPE_RAR)) {
        archCmd(&sb, L"UnRAR.exe", L" lt -p- \"%s\"", g_app.file);
        WCHAR protCmd[PATHBUF * 4];
        strCopy(protCmd, COUNT_OF(protCmd), sbStr(&sb));
        sbClear(&sb);
        archCmd(&sb, L"UnRAR.exe", L" t -p\"%%PASSWORD%%\" \"%s\"", g_app.file);
        WCHAR testCmd[PATHBUF * 4];
        strCopy(testCmd, COUNT_OF(testCmd), sbStr(&sb));
        WCHAR *pw = findArchivePassword(protCmd, testCmd, L"encrypted", NULL, 0, L"All OK");
        sbClear(&sb);
        if (pw) archCmd(&sb, L"UnRAR.exe", L" x -kb -p\"%s\" \"%s\"", pw, g_app.file);
        else archCmd(&sb, L"UnRAR.exe", L" x -kb \"%s\"", g_app.file);
        free(pw);
        runSimple(sbStr(&sb), g_app.outdir, SW_SHOW, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_RGSS)) {
        if (hasNetFramework(L"2", 1)) {
            binCmd(&sb, L"RgssDecrypter.exe", L" -p -o=\"%s\" \"%s\"", g_app.outdir, g_app.file);
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 1);
        }
    }
    else if (strEqI(arctype, TYPE_ROBO)) {
        WCHAR args[PATHBUF];
        _snwprintf(args, COUNT_OF(args), L" /unpack=\"%s\"", g_app.outdir);
        StrBuf we;
        sbInit(&we);
        warnExecute(g_app.file, &we);
        ShellExecuteW(NULL, L"open", g_app.file, args, g_app.filedir, SW_SHOW);
        sbFree(&we);
    }
    else if (strEqI(arctype, TYPE_RPA)) {
        binCmd(&sb, L"unrpa.exe", L" -m -v --continue-on-error -p \"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.exeDir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_SFARK)) {
        binCmd(&sb, L"sfarkxtc.exe", L" \"%s\" \"%s\\%s.sf2\"", g_app.file, g_app.outdir, g_app.filename);
        runSimple(sbStr(&sb), g_app.filedir, SW_SHOW, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_SQLITE)) {
        binCmd(&sb, L"sqlite3.exe", L" \"%s\" \".dump\"", g_app.file);
        WCHAR *dump = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
        if (dump) {
            WCHAR outFile[PATHBUF];
            _snwprintf(outFile, PATHBUF, L"%s\\%s.sql", g_app.outdir, g_app.filename);
            ensureParentDir(outFile);
            HANDLE h = CreateFileW(outFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD wr;
                /* write the SQL dump as UTF-8 text (AutoIt wrote ANSI) */
                int n = WideCharToMultiByte(CP_UTF8, 0, dump, -1, NULL, 0, NULL, NULL);
                if (n > 0) {
                    char *utf8 = (char *)malloc((size_t)n);
                    if (utf8) {
                        WideCharToMultiByte(CP_UTF8, 0, dump, -1, utf8, n, NULL, NULL);
                        WriteFile(h, utf8, (DWORD)(n - 1), &wr, NULL);
                        free(utf8);
                    }
                }
                CloseHandle(h);
            }
            free(dump);
        }
    }
    else if (strEqI(arctype, TYPE_SUPERDAT)) {
        WCHAR args[PATHBUF], logf[PATHBUF];
        _snwprintf(logf, PATHBUF, L"%s\\SuperDAT.log", g_app.outdir);
        _snwprintf(args, COUNT_OF(args), L" /LOGFILE \"%s\" /e \"%s\"", logf, g_app.outdir);
        StrBuf we;
        sbInit(&we);
        warnExecute(g_app.file, &we);
        ShellExecuteW(NULL, L"open", g_app.file, args, g_app.outdir, SW_SHOW);
        sbFree(&we);
    }
    else if (strEqI(arctype, TYPE_SWF)) {
        /* basic SWF extraction via swfextract -a (all) */
        binCmd(&sb, L"swfextract.exe", L" \"%s\"", g_app.file);
        WCHAR *ret = fetchStdout(sbStr(&sb), g_app.filedir, SW_HIDE, 0, 0, 0, 0);
        free(ret);
        /* extract all IDs: not fully ported, use per-line parsing of output is omitted */
        Cout(L"SWF content extraction: limited support in C port");
    }
    else if (strEqI(arctype, TYPE_TTARCH)) {
        if (g_app.ttarchfailed) return 0;
        g_app.ttarchfailed = 1;
    }
    else if (strEqI(arctype, TYPE_UHA)) {
        binCmd(&sb, L"UNUHARC06.EXE", L" x -t\"%s\" \"%s\"", g_app.outdir, g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
        __int64 sz = 0;
        dirGetSize(g_app.outdir, &sz);
        if (g_app.success != RESULT_SUCCESS || sz <= g_app.initdirsize) {
            sbClear(&sb);
            binCmd(&sb, L"UHARC04.EXE", L" x -t\"%s\" \"%s\"", g_app.outdir, g_app.file);
            runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
            dirGetSize(g_app.outdir, &sz);
            if (g_app.success != RESULT_SUCCESS || sz <= g_app.initdirsize) {
                WCHAR shortOut[PATHBUF], shortFile[PATHBUF];
                GetShortPathNameW(g_app.outdir, shortOut, PATHBUF);
                GetShortPathNameW(g_app.file, shortFile, PATHBUF);
                sbClear(&sb);
                binCmd(&sb, L"UHARC02.EXE", L" x -t%s %s", shortOut, shortFile);
                runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 1, 1);
            }
        }
    }
    else if (strEqI(arctype, TYPE_UIF)) {
        showTrayMessageBox(L"Extracting UIF Disk Image (Stage 1)");
        _snwprintf(sPath, PATHBUF, L"%s\\%s", g_app.outdir, g_app.filename);
        binCmd(&sb, L"uif2iso.exe", L" \"%s\" \"%s\"", g_app.file, sPath);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_UNITYPACKAGE)) {
        WCHAR savedOut[PATHBUF];
        strCopy(savedOut, PATHBUF, g_app.outdir);
        strCopy(g_app.outdir, PATHBUF, tempoutdir);
        extract(TYPE_7Z, DISP_NONE, L"gz", 1, 0);
        WCHAR arch[PATHBUF];
        pathJoin(arch, PATHBUF, tempoutdir, L"archtemp.tar");
        if (pathExists(arch)) {
            sbClear(&sb);
            archCmd(&sb, L"7z.exe", L" x \"%s\"", arch);
            runSimple(sbStr(&sb), tempoutdir, SW_HIDE, 1, 1, 1, 1);
            fileDeleteRetry(arch, 0);
        }
        strCopy(g_app.outdir, PATHBUF, savedOut);
    }
    else if (strEqI(arctype, TYPE_UNREAL)) {
        if (hasPlugin(L"umodel.exe", 0)) {
            binCmd(&sb, L"umodel.exe", L" -export -all -sounds -3rdparty -path=\"%s\" -out=\"%s\" *", g_app.filedir, g_app.outdir);
            runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 0, 1);
        }
    }
    else if (strEqI(arctype, TYPE_VIDEO)) {
        if (hasFFMPEG()) {
            archCmd(&sb, L"ffmpeg.exe", L" -i \"%s\"", g_app.file);
            WCHAR *ret = fetchStdout(sbStr(&sb), g_app.outdir, SW_HIDE, 0, 0, 0, 0);
            if (!ret || strContains(ret, L"Invalid data found when processing input") || !strContains(ret, L"Stream")) {
                free(ret);
                terminateApp(USTATUS_FAILED, g_app.file, arctype, disp);
            }
            free(ret);
            /* full per-stream extraction is simplified to audio conversion */
            WCHAR outName[PATHBUF];
            _snwprintf(outName, COUNT_OF(outName), L"%s\\%s.wav", g_app.outdir, getFileName());
            sbClear(&sb);
            archCmd(&sb, L"ffmpeg.exe", L" -i \"%s\" -acodec copy -vn \"%s\"", g_app.file, outName);
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 1, 0);
        }
    }
    else if (strEqI(arctype, TYPE_VIDEO_CONVERT)) {
        if (hasFFMPEG()) {
            archCmd(&sb, L"ffmpeg.exe", L" -i \"%s\" \"%s.mp4\"", g_app.file, getFileName());
            runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 0, 1);
        }
    }
    else if (strEqI(arctype, TYPE_VISIONAIRE3)) {
        WCHAR tmp[PATHBUF];
        _snwprintf(tmp, PATHBUF, L"%s\\names.txt", g_app.outdir);
        binCmd(&sb, L"VIS3Ext.exe", L" \"%s\" /force", g_app.file);
        runSimple(sbStr(&sb), g_app.outdir, SW_HIDE, 1, 1, 0, 0);
    }
    else if (strEqI(arctype, TYPE_WISE)) {
        binCmd(&sb, L"e_wise_w.exe", L" \"%s\" \"%s\"", g_app.file, g_app.outdir);
        runSimple(sbStr(&sb), g_app.filedir, SW_MINIMIZE, 1, 1, 1, 1);
    }
    else if (strEqI(arctype, TYPE_WIX)) {
        if (hasNetFramework(L"4", 1)) {
            binCmd(&sb, L"dark\\dark.exe", L" -x \"%s\" \"%s\"", g_app.outdir, g_app.file);
            runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 1, 0, 1);
        }
    }
    else if (strEqI(arctype, TYPE_WOLF)) {
        if (hasPlugin(L"WolfDec.exe", 0)) {
            WCHAR full[PATHBUF * 2];
            _snwprintf(full, COUNT_OF(full), L"WolfDec.exe \"%s\"", g_app.file);
            runInTempOutdir(tempoutdir, full, g_app.outdir, SW_MINIMIZE, 1, 1, 0, 1);
        }
    }
    else if (strEqI(arctype, TYPE_ZIP)) {
        if (!extract(TYPE_7Z, DISP_NONE, additionalParams, 0, 1)) {
            binCmd(&sb, L"unzip.exe", L" -x \"%s\"", g_app.file);
            runSimple(sbStr(&sb), g_app.outdir, SW_MINIMIZE, 1, 0, 1, 1);
        }
    }
    else if (strEqI(arctype, TYPE_ZOO)) {
        movePath(g_app.file, tempoutdir, 8, 0);
        binCmd(&sb, L"unzoo.exe", L" -x %s", g_app.filenamefull);
        runSimple(sbStr(&sb), tempoutdir, SW_HIDE, 1, 1, 1, 1);
        WCHAR tmp[PATHBUF];
        pathJoin(tmp, PATHBUF, tempoutdir, g_app.filenamefull);
        movePath(tmp, g_app.file, 0, 0);
        moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 0);
    }
    else if (strEqI(arctype, TYPE_ZPAQ)) {
        archCmd(&sb, L"zpaq.exe", L" x \"%s\" -to \"%s\"", g_app.file, g_app.outdir);
        runSimple(sbStr(&sb), g_app.outdir, SW_SHOW, 1, 1, 0, 1);
    }
    else {
        pluginExtract(arctype, tempoutdir);
    }

    deleteTrayMessageBox();
    sbFree(&sb);
    sbFree(&sFileType);

    /* success evaluation */
    Cout(L"Extraction finished, success: %d", g_app.success);
    if (pathExists(tempoutdir)) dirRemoveRecursive(tempoutdir);
    pathAppendSep(g_app.outdir, PATHBUF);

    if (g_app.success == RESULT_NOFREESPACE) terminateApp(USTATUS_NOFREESPACE, NULL, NULL, NULL);
    if (g_app.success == RESULT_UNKNOWN) {
        __int64 size = 0;
        dirGetSize(g_app.outdir, &size);
        FILETIME nowFt;
        int timeSame = 0;
        if (g_app.hasDirmtime && getFileTimeWrite(g_app.outdir, &nowFt)) {
            timeSame = CompareFileTime(&nowFt, &g_app.dirmtime) == 0;
        }
        if ((g_app.initdirsize > -1 && size <= g_app.initdirsize) || timeSame) {
            if (strEqI(arctype, L"ace") && strEqI(g_app.fileext, L"exe")) {
                g_app.success = RESULT_UNKNOWN;
                return 0;
            }
            g_app.success = RESULT_FAILED;
        }
    }

    if (g_app.success == RESULT_FAILED) {
        if (!returnFail) terminateApp(USTATUS_FAILED, g_app.file, arctype, disp);
        g_app.success = RESULT_UNKNOWN;
        return 0;
    }
    if (!returnSuccess) terminateApp(USTATUS_SUCCESS, g_app.filenamefull, arctype, disp);
    g_app.success = RESULT_UNKNOWN;
    return 1;
}




