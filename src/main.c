/* Universal Extractor 2 - C/WinAPI port: entry point, command line, termination */
#include "app.h"

int g_argc = 0;
WCHAR **g_argv = NULL;
WCHAR g_cmdRaw[PATHBUF * 2] = { 0 };

/* list of all built-in extraction types (mirrors $aExtractionTypes) */
static const WCHAR *kExtractionTypes[] = {
    TYPE_7Z, TYPE_ACE, TYPE_ACTUAL, TYPE_AI, TYPE_ALZ, TYPE_ARC_CONV, TYPE_AUDIO, TYPE_BCM, TYPE_BOOTIMG,
    TYPE_CAB, TYPE_CHD, TYPE_CHM, TYPE_CI, TYPE_CIC, TYPE_CTAR, TYPE_DGCA, TYPE_DAA, TYPE_DCP, TYPE_EI, TYPE_ENIGMA, TYPE_FEAD,
    TYPE_FORGE, TYPE_FREEARC, TYPE_FSB, TYPE_GARBRO, TYPE_GHOST, TYPE_HLP, TYPE_INNO, TYPE_ISCAB, TYPE_ISCRIPT, TYPE_ISEXE, TYPE_ISZ,
    TYPE_KGB, TYPE_LZ, TYPE_LZO, TYPE_LZX, TYPE_MOLE, TYPE_MSCF, TYPE_MSI, TYPE_MSM, TYPE_MSP, TYPE_MSU, TYPE_NBH, TYPE_NSIS,
    TYPE_PDF, TYPE_PEA, TYPE_QBMS, TYPE_RAI, TYPE_RAR, TYPE_RGSS, TYPE_ROBO, TYPE_RPA, TYPE_SFARK, TYPE_SIS, TYPE_SQLITE,
    TYPE_SUPERDAT, TYPE_SWF, TYPE_SWFEXE, TYPE_THINSTALL, TYPE_TTARCH, TYPE_UHA, TYPE_UIF, TYPE_UNITYPACKAGE, TYPE_UNREAL,
    TYPE_VIDEO, TYPE_VIDEO_CONVERT, TYPE_VISIONAIRE3, TYPE_VSSFX, TYPE_VSSFX_PATH, TYPE_WISE, TYPE_WIX, TYPE_WOLF, TYPE_ZIP,
    TYPE_ZOO, TYPE_ZPAQ
};

static int isKnownType(const WCHAR *t) {
    for (size_t i = 0; i < COUNT_OF(kExtractionTypes); ++i)
        if (wcscmp(kExtractionTypes[i], t) == 0) return 1;
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.defdir, L"*.ini");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            WCHAR name[128];
            strCopy(name, COUNT_OF(name), fd.cFileName);
            size_t l = wcslen(name);
            if (l > 4) name[l - 4] = 0;
            if (wcscmp(name, t) == 0 && !strEqI(name, L"registry")) { FindClose(h); return 1; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return 0;
}

static void selectExtractorInteractive(void) {
    WCHAR **items = NULL;
    int count = 0, cap = 0;
    for (size_t i = 0; i < COUNT_OF(kExtractionTypes); ++i) {
        if (count >= cap) { cap = cap ? cap * 2 : 64; items = (WCHAR **)realloc(items, cap * sizeof(WCHAR *)); }
        items[count++] = _wcsdup(kExtractionTypes[i]);
    }
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, g_app.defdir, L"*.ini");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            WCHAR name[128];
            strCopy(name, COUNT_OF(name), fd.cFileName);
            size_t l = wcslen(name);
            if (l > 4) name[l - 4] = 0;
            if (strEqI(name, L"registry")) continue;
            if (count >= cap) { cap = cap * 2; items = (WCHAR **)realloc(items, cap * sizeof(WCHAR *)); }
            items[count++] = _wcsdup(name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    WCHAR clean[128];
    strCopy(clean, COUNT_OF(clean), langGet(L"SCAN_FILE"));
    for (WCHAR *p = clean; *p; ++p) if (*p == L'&') memmove(p, p + 1, (wcslen(p)) * sizeof(WCHAR));
    const WCHAR *sel = guiMethodSelectList(L"Universal Extractor", (const WCHAR *const *)items, count, clean, L"METHOD_EXTRACTOR_SELECT_LABEL");
    if (sel && *sel && !strEqI(sel, clean)) {
        strCopy(g_app.sArcTypeOverride, COUNT_OF(g_app.sArcTypeOverride), sel);
    } else {
        for (int i = 0; i < count; ++i) free(items[i]);
        free(items);
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    }
    for (int i = 0; i < count; ++i) free(items[i]);
    free(items);
}

static void parseTypeArg(const WCHAR *arg) {
    const WCHAR *val = arg + 5; /* after "/type" */
    if (*val == L'=') val++;
    WCHAR typePart[128];
    strCopy(typePart, COUNT_OF(typePart), val);
    if (typePart[0]) {
        if (!isKnownType(typePart)) {
            /* split trailing digits into sMethodSelectOverride */
            size_t l = wcslen(typePart);
            WCHAR digits[32] = { 0 };
            size_t dl = 0;
            while (l > 0 && iswdigit(typePart[l - 1]) && dl < COUNT_OF(digits) - 1) {
                digits[dl++] = typePart[l - 1];
                typePart[--l] = 0;
            }
            for (size_t i = 0; i < dl / 2; ++i) {
                WCHAR c = digits[i]; digits[i] = digits[dl - 1 - i]; digits[dl - 1 - i] = c;
            }
            digits[dl] = 0;
            if (isKnownType(typePart)) {
                strCopy(g_app.sMethodSelectOverride, COUNT_OF(g_app.sMethodSelectOverride), digits);
            }
        }
        strCopy(g_app.sArcTypeOverride, COUNT_OF(g_app.sArcTypeOverride), typePart);
    } else {
        selectExtractorInteractive();
    }
    Cout(L"Arctype override: %s", g_app.sArcTypeOverride);
    Cout(L"Method select override: %s", g_app.sMethodSelectOverride);
}

static void parseCommandLine(void) {
    if (g_argc <= 1) {
        g_app.prompt = 1;
        return;
    }
    g_app.extract = 1;
    Cout(L"Command line parameters: %s", g_cmdRaw);

    int hasSilent = 0, hasNoLog = 0, hasBatch = 0, hasClose = 0, hasScan = 0;
    for (int i = 1; i < g_argc; ++i) {
        if (strEqI(g_argv[i], L"/silent")) hasSilent = 1;
        if (strEqI(g_argv[i], L"/nolog")) hasNoLog = 1;
        if (strEqI(g_argv[i], L"/batch")) hasBatch = 1;
        if (strEqI(g_argv[i], L"/close")) hasClose = 1;
    }
    if (hasSilent) g_app.silentmode = 1;
    if (hasNoLog) g_app.bOptCreateLog = 0;

    const WCHAR *a1 = g_argv[1];
    if (strEqI(a1, L"/help") || strEqI(a1, L"/?") || strEqI(a1, L"-h") || strEqI(a1, L"/h") ||
        strEqI(a1, L"-?") || strEqI(a1, L"--help")) {
        terminateApp(USTATUS_SYNTAX, NULL, NULL, NULL);
    } else if (strEqI(a1, L"/afterupdate")) {
        afterUpdate();
    } else if (strEqI(a1, L"/update")) {
        checkUpdate(UPDATEMSG_PROMPT, 0, UPDATE_ALL, 1);
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    } else if (strEqI(a1, L"/updatehelper") || strEqI(a1, L"/updatehelpers")) {
        checkUpdate(UPDATEMSG_SILENT, 0, UPDATE_HELPER, 1);
        g_app.prompt = 1;
    } else if (strEqI(a1, L"/plugins")) {
        g_app.prompt = 1;
        guiPlugins(NULL, NULL);
    } else if (strEqI(a1, L"/uninstall")) {
        int removeUserData = 0;
        for (int i = 1; i < g_argc; ++i)
            if (strEqI(g_argv[i], L"/removeuserdata")) removeUserData = 1;
        (void)removeUserData;
        guiUninstall();
    } else if (strEqI(a1, L"/batchclear")) {
        guiBatchClear();
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    } else {
        /* Flexible option parsing: options may appear in any order.
           First non-option argument is the input file, a second non-option
           argument is the destination directory. */
        WCHAR fileArg[PATHBUF] = { 0 };
        const WCHAR *typeArg = NULL;
        for (int i = 1; i < g_argc; ++i) {
            const WCHAR *a = g_argv[i];
            if (strEqI(a, L"/silent") || strEqI(a, L"/nolog") || strEqI(a, L"/batch") || strEqI(a, L"/close"))
                continue;
            if (strEqI(a, L"/scan")) { hasScan = 1; continue; }
            if (strStartsWithI(a, L"/type")) { typeArg = a; continue; }
            if (strEqI(a, L"/sub") || strEqI(a, L"/last")) {
                if (!g_app.outdir[0]) { strCopy(g_app.outdir, PATHBUF, a); g_app.bOptOpenOutDir = 0; }
                continue;
            }
            if (a[0] == L'/' || a[0] == L'-') {
                Cout(L"Ignoring unknown option %s", a);
                continue;
            }
            if (!fileArg[0]) { strCopy(fileArg, PATHBUF, a); continue; }
            if (!g_app.outdir[0]) {
                strCopy(g_app.outdir, PATHBUF, a);
                pathFull(g_app.outdir, g_app.outdir, PATHBUF);
                g_app.bOptOpenOutDir = 0;
            }
        }

        if (!fileArg[0]) {
            g_app.prompt = 1;
            if (hasClose) terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
            return;
        }

        pathFull(fileArg, g_app.file, PATHBUF);
        if (!pathExists(g_app.file)) terminateApp(USTATUS_INVALIDFILE, g_app.file, NULL, NULL);

        if (hasScan) {
            g_app.extract = 0;
            g_app.bOptCreateLog = 0;
        }
        if (typeArg) parseTypeArg(typeArg);

        if (hasBatch) {
            addToBatch();
            terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
        }

        /* Show the GUI when only the input file was passed */
        if (!hasScan && !hasSilent && !hasBatch && !typeArg && !g_app.outdir[0]) g_app.prompt = 1;
    }

    if (hasClose) terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
}

static void createGuid(WCHAR *out, size_t cap) {
    GUID guid;
    if (CoCreateGuid(&guid) == S_OK) {
        _snwprintf(out, cap, L"%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                   guid.Data1, guid.Data2, guid.Data3, guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
                   guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7]);
    } else {
        _snwprintf(out, cap, L"%08X-%04X", GetTickCount(), rand() & 0xFFFF);
    }
}

/* ================================================================ */
/* terminateApp - mirror of AutoIt terminate()                       */
/* ================================================================ */
void terminateApp(const WCHAR *status, const WCHAR *fname, const WCHAR *arctype, const WCHAR *arcdisp) {
    int bLogSaved = 0, exitcode = 0;
    WCHAR shortStatus[128];
    StrBuf sFileType;
    sbInit(&sFileType);
    filetypeGet(0, 0, &sFileType);

    if (strEqI(status, USTATUS_SUCCESS)) strCopy(shortStatus, COUNT_OF(shortStatus), arctype ? arctype : L"");
    else strCopy(shortStatus, COUNT_OF(shortStatus), status ? status : L"");

    if (g_app.iUnicodeMode) {
        Cout(L"Renaming unicode file");
        WCHAR msg[PATHBUF + 64];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s", langGet(L"MOVING_FILE"), g_app.oldoutdir);
        showTrayMessageBox(msg);
        if (g_app.iUnicodeMode == UNICODE_MOVE) {
            fileMoveEx(g_app.file, g_app.oldpath, 1);
        } else {
            if (!SHFileOperationW(&(SHFILEOPSTRUCTW){
                    .wFunc = FO_DELETE, .pFrom = g_app.file, .fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI
                })) {
                /* SHFileOperation returns 0 on success */
            } else {
                Cout(L"Failed to recycle file");
            }
        }
        Cout(L"Moving extracted files: %d", dirMoveEx(g_app.outdir, g_app.oldoutdir, 0));
        fname = g_app.sUnicodeName;
        strCopy(g_app.file, PATHBUF, g_app.oldpath);
        strCopy(g_app.outdir, PATHBUF, g_app.oldoutdir);
    }

    deleteTrayMessageBox();
    tridLibClose();

    if (g_app.warningCount > 0) {
        Cout(L"Warnings:");
        for (int i = 0; i < g_app.warningCount; ++i) Cout(L"%s", g_app.warnings[i]);
    }

    if (!g_app.silentmode && getBatchQueue()) g_app.silentmode = 1;

    /* local statistics */
    {
        int v = iniReadInt(g_app.prefs, L"Statistics", status ? status : L"", 0);
        iniWriteInt(g_app.prefs, L"Statistics", status ? status : L"", v + 1);
        if (strEqI(status, USTATUS_SUCCESS) && arctype) {
            int a = iniReadInt(g_app.prefs, L"Statistics", arctype, 0);
            iniWriteInt(g_app.prefs, L"Statistics", arctype, a + 1);
        }
    }

    if (g_app.hMutex) { CloseHandle(g_app.hMutex); g_app.hMutex = NULL; }

    const WCHAR *disp = arcdisp ? arcdisp : L"";
    if (strEqI(status, USTATUS_SYNTAX)) {
        guiShowCommandLineHelp();
    } else if (strEqI(status, USTATUS_FILEINFO)) {
        if (g_app.silentmode) {
            ensureDir(g_app.logdir);
            HANDLE h = CreateFileW(g_app.fileScanLogFile, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                StrBuf sb;
                sbInit(&sb);
                sbAppendFmt(&sb, L"%s\r\n\r\n%s\r\n------------------------------------------------------------\r\n",
                            g_app.file, sbStr(&sFileType));
                /* write UTF-16 with BOM if new file */
                LARGE_INTEGER sz;
                GetFileSizeEx(h, &sz);
                DWORD wr;
                if (sz.QuadPart == 0) { WORD bom = 0xFEFF; WriteFile(h, &bom, 2, &wr, NULL); }
                WriteFile(h, sb.buf, (DWORD)(sb.len * sizeof(WCHAR)), &wr, NULL);
                sbFree(&sb);
                CloseHandle(h);
            }
        } else {
            if (g_app.filetypeCount < 1) {
                guiShowUnknownExt();
                exitcode = 4;
            } else {
                guiShowFileScan();
            }
        }
    } else if (strEqI(status, USTATUS_UNKNOWNEXE)) {
        guiShowUnknownExt();
        exitcode = 3;
    } else if (strEqI(status, USTATUS_UNKNOWNEXT)) {
        guiShowUnknownExt();
        exitcode = 4;
    } else if (strEqI(status, USTATUS_INVALIDFILE)) {
        promptBox(MB_ICONERROR, L"INVALID_FILE", 1, g_app.file);
        exitcode = 5;
    } else if (strEqI(status, USTATUS_INVALIDDIR)) {
        promptBox(MB_ICONERROR, L"INVALID_DIR", 1, fname);
        exitcode = 5;
    } else if (strEqI(status, USTATUS_NOTPACKED)) {
        promptBox(MB_ICONWARNING, L"NOT_PACKED", 2, g_app.file, sbStr(&sFileType));
        exitcode = 6;
    } else if (strEqI(status, USTATUS_NOTSUPPORTED)) {
        guiShowErrorWithFeedback(L"NOT_SUPPORTED_TITLE", langGet1(L"NOT_SUPPORTED", g_app.filename));
        exitcode = 7;
    } else if (strEqI(status, USTATUS_MISSINGEXE)) {
        promptBox(MB_ICONWARNING, L"MISSING_EXE", 2, g_app.file, arctype);
        exitcode = 8;
    } else if (strEqI(status, USTATUS_TIMEOUT)) {
        promptBox(MB_ICONWARNING, L"EXTRACT_TIMEOUT", 1, g_app.file);
        exitcode = 9;
    } else if (strEqI(status, USTATUS_PASSWORD)) {
        promptBox(MB_ICONWARNING, L"WRONG_PASSWORD", 2, g_app.file, langGet(L"MENU_EDIT_LABEL"));
        exitcode = 10;
    } else if (strEqI(status, USTATUS_MISSINGDEF)) {
        promptBox(MB_ICONWARNING, L"MISSING_DEFINITION", 2, g_app.file, fname);
        exitcode = 11;
    } else if (strEqI(status, USTATUS_MOVEFAILED)) {
        promptBox(MB_ICONWARNING, L"MOVE_FAILED", 2, g_app.file, fname);
        exitcode = 12;
    } else if (strEqI(status, USTATUS_NOFREESPACE)) {
        promptBox(MB_ICONERROR, L"NO_FREE_SPACE_ERROR", 1, fname);
        exitcode = 13;
    } else if (strEqI(status, USTATUS_MISSINGPART)) {
        promptBox(MB_ICONWARNING, L"MISSING_PART", 1, g_app.file);
        exitcode = 14;
    } else if (strEqI(status, USTATUS_FAILED)) {
        if (!g_app.silentmode && promptBox(MB_ICONERROR | MB_YESNO, L"EXTRACT_FAILED", 2, g_app.filenamefull, disp)) {
            WCHAR logPath[PATHBUF];
            saveLog(status, logPath, PATHBUF);
            ShellExecuteW(NULL, L"open", logPath, NULL, NULL, SW_SHOW);
            bLogSaved = 1;
        }
        exitcode = 1;
    } else if (strEqI(status, USTATUS_SUCCESS)) {
        if (g_app.eOptDeleteSourceFile == OPTION_DELETE ||
            (g_app.eOptDeleteSourceFile == OPTION_ASK && !g_app.silentmode && promptBox(MB_ICONQUESTION | MB_YESNO, L"FILE_DELETE", 1, g_app.file))) {
            Cout(L"Deleting source file %s", g_app.file);
            DeleteFileW(g_app.file);
        }
        if (g_app.bOptOpenOutDir && !g_app.silentmode) {
            Cout(L"Opening explorer at %s", g_app.outdir);
            ShellExecuteW(NULL, L"open", g_app.outdir, NULL, NULL, SW_SHOW);
        }
    }

    if (exitcode != 0 && g_app.silentmode && g_app.extract) {
        ensureDir(g_app.logdir);
        WCHAR logPath[PATHBUF];
        pathJoin(logPath, PATHBUF, g_app.logdir, L"errorlog.txt");
        HANDLE h = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            WCHAR line[PATHBUF * 2];
            WCHAR upStatus[128];
            strCopy(upStatus, COUNT_OF(upStatus), status ? status : L"");
            CharUpperW(upStatus);
            _snwprintf(line, COUNT_OF(line), L"%s %s (%s) - %s\r\n", getDateTimeStr(),
                       g_app.filenamefull[0] ? g_app.filenamefull : (fname ? fname : L""),
                       upStatus, arctype ? arctype : L"");
            DWORD wr;
            LARGE_INTEGER sz;
            GetFileSizeEx(h, &sz);
            if (sz.QuadPart == 0) { WORD bom = 0xFEFF; WriteFile(h, &bom, 2, &wr, NULL); }
            WriteFile(h, line, (DWORD)(wcslen(line) * sizeof(WCHAR)), &wr, NULL);
            CloseHandle(h);
        }
    }

    if (g_app.createdir && !strEqI(status, USTATUS_SUCCESS)) {
        __int64 sz = 0;
        dirGetSize(g_app.outdir, &sz);
        if (sz == 0) dirRemoveRecursive(g_app.outdir);
    }

    Cout(L"Terminating - Status: %s", status ? status : L"");

    if (g_app.bOptCreateLog && !bLogSaved &&
        !(strEqI(status, USTATUS_SILENT) || strEqI(status, USTATUS_SYNTAX) || strEqI(status, USTATUS_FILEINFO) ||
          strEqI(status, USTATUS_NOTPACKED) || strEqI(status, USTATUS_BATCH))) {
        saveLog(shortStatus, NULL, 0);
    } else if (strEqI(status, USTATUS_FILEINFO) && g_app.silentmode) {
        saveLog(shortStatus, NULL, 0);
    }

    if (g_app.batchEnabled == 1 && !strEqI(status, USTATUS_SILENT)) {
        batchQueuePop();
    } else if (g_app.bOptKeepOpen && g_argc <= 1 && !strEqI(status, USTATUS_SILENT)) {
        WCHAR self[PATHBUF];
        getAppPath(self, PATHBUF);
        ShellExecuteW(NULL, L"open", self, NULL, NULL, SW_SHOW);
    }

    if (!strEqI(status, USTATUS_SILENT)) {
        if (!g_app.silentmode) checkUpdate(UPDATEMSG_FOUND_ONLY, 1, UPDATE_ALL, 0);
    }

    sbFree(&sFileType);
    ExitProcess((UINT)exitcode);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    (void)hInst; (void)hPrev; (void)nShow;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    {
        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
        InitCommonControlsEx(&icc);
    }
    rngSeed();
    logInit();
    initPaths();

    g_cmdRaw[0] = 0;
    GetCommandLineW();
    g_argv = CommandLineToArgvW(GetCommandLineW(), &g_argc);
    if (g_argc > 1) {
        /* raw params = command line without program name */
        const WCHAR *cl = GetCommandLineW();
        const WCHAR *p = cl;
        if (*p == L'"') { p++; while (*p && *p != L'"') p++; if (*p == L'"') p++; }
        else { while (*p && !iswspace(*p)) p++; }
        while (*p && iswspace(*p)) p++;
        strCopy(g_cmdRaw, COUNT_OF(g_cmdRaw), p);
    }

    if (!pathExists(g_app.sEnglishLangFile) && !pathIsDirectory(g_app.langdir)) {
        guiMessage(MB_ICONERROR, APP_NAME, L"No language file found.");
        ExitProcess(99);
    }

    readPrefs();
    Cout(L"Starting %s %s", APP_NAME, APP_VERSION);

    parseCommandLine();
    guiCreateTray();

    if (!g_app.sOptGuid[0]) {
        WCHAR guid[96];
        createGuid(guid, COUNT_OF(guid));
        _snwprintf(g_app.sOptGuid, COUNT_OF(g_app.sOptGuid), L"%s-%s", APP_VERSIONID, guid);
        Cout(L"Created user ID: %s", g_app.sOptGuid);
        savePref(L"ID", g_app.sOptGuid);
        /* Only show the interactive first-start wizard when the GUI is used;
           silent/command-line runs (e.g. the test suite) must not block. */
        if (g_app.prompt && !g_app.silentmode) guiFirstStart();
    }

    if (!pathIsDirectory(g_app.bindir)) {
        guiMessage(MB_ICONERROR, APP_NAME, langGet(L"PROGRAM_FILES_MISSING"));
        ExitProcess(99);
    }

    if (g_app.prompt) {
        createMainGui();
        checkUpdate(UPDATEMSG_FOUND_ONLY, 1, UPDATE_ALL, 0);
        MSG msg;
        while (g_app.guiMainOpen && GetMessageW(&msg, NULL, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_app.guiStartExtract) {
            /* GUI closed without starting extraction */
            guiDestroyTray();
            ExitProcess(0);
        }
    }

    WCHAR mutexName[256];
    _snwprintf(mutexName, COUNT_OF(mutexName), L"%s %s", APP_NAME, APP_VERSION);
    g_app.hMutex = CreateMutexW(NULL, TRUE, mutexName);
    if (g_app.hMutex && GetLastError() == ERROR_ALREADY_EXISTS && g_app.extract) {
        addToBatch();
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    }

    startExtraction();
    terminateApp(USTATUS_UNKNOWNEXT, g_app.file, g_app.fileext, NULL);
    return 0;
}

