/* Universal Extractor 2 - C/WinAPI port: paths and preferences */
#include "app.h"

App g_app;

void initPaths(void) {
    WCHAR sysdir[PATHBUF], comspec[PATHBUF];
    getAppPath(g_app.exeDir, PATHBUF);
    pathDirName(g_app.exeDir, g_app.exeDir, PATHBUF);

    pathJoin(g_app.bindir, PATHBUF, g_app.exeDir, L"bin\\");
    pathJoin(g_app.langdir, PATHBUF, g_app.exeDir, L"lang\\");
    pathJoin(g_app.defdir, PATHBUF, g_app.exeDir, L"def\\");
    pathJoin(g_app.docsdir, PATHBUF, g_app.exeDir, L"docs\\");
    pathJoin(g_app.iconsdir, PATHBUF, g_app.exeDir, L"support\\Icons\\");
    pathJoin(g_app.licensedir, PATHBUF, g_app.docsdir, L"third-party\\");
    pathJoin(g_app.sUpdater, PATHBUF, g_app.exeDir, L"UniExtractUpdater.exe");
    pathJoin(g_app.sUpdaterNoAdmin, PATHBUF, g_app.exeDir, L"UniExtractUpdater_NoAdmin.exe");
    pathJoin(g_app.sEnglishLangFile, PATHBUF, g_app.exeDir, L"English.ini");
    pathJoin(g_app.sLogoFile, PATHBUF, g_app.iconsdir, L"uniextract.png");
    strCopy(g_app.sUniExtract, PATHBUF, g_app.exeDir);
    pathAppendSep(g_app.sUniExtract, PATHBUF);
    strCat(g_app.sUniExtract, PATHBUF, L"UniExtract.exe");

    GetSystemDirectoryW(sysdir, PATHBUF);
    if (GetEnvironmentVariableW(L"ComSpec", comspec, PATHBUF) == 0 || !pathExists(comspec)) {
        pathJoin(comspec, PATHBUF, sysdir, L"cmd.exe");
    }
    _snwprintf(g_app.cmdPrefix, PATHBUF, L"\"%s\" /d /s /c ", comspec);

    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
        si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_IA64) {
        g_app.reg64 = 64;
        g_app.iOsArch = 64;
        pathJoin(g_app.archdir, PATHBUF, g_app.bindir, L"x64\\");
    } else {
        g_app.reg64 = 0;
        g_app.iOsArch = 32;
        pathJoin(g_app.archdir, PATHBUF, g_app.bindir, L"x86\\");
    }

    /* defaults (same as AutoIt global initializers) */
    g_app.history = 1;
    g_app.bOptWarnExecute = 1;
    g_app.bOptCheckFreeSpace = 1;
    g_app.bOptHideStatusBoxIfFullscreen = 1;
    g_app.eOptDeleteSourceFile = OPTION_KEEP;
    g_app.Timeout = 60000;
    g_app.iOptUpdateInterval = 1;
    strCopy(g_app.lastupdate, COUNT_OF(g_app.lastupdate), L"2010/12/05");
    g_app.iCleanup = OPTION_MOVE;
    g_app.extract = 1;
    g_app.checkUnicode = 1;
    g_app.bOptExtractVideo = 1;
    g_app.iOptGuiPosX = -1;
    g_app.iOptGuiPosY = -1;
    g_app.iOptGuiWidth = -1;
    g_app.iOptGuiHeight = -1;
    g_app.eCustomPromptSetting = PROMPT_ASK;
    strCopy(g_app.sUpdateURL, COUNT_OF(g_app.sUpdateURL), URL_UPDATE_STABLE);
}

void savePref(const WCHAR *name, const WCHAR *value) {
    iniWrite(g_app.prefs, L"UniExtract Preferences", name, value);
    Cout(L"Saving: %s = %s", name, value);
}

void savePrefInt(const WCHAR *name, int value) {
    WCHAR buf[32];
    _snwprintf(buf, COUNT_OF(buf), L"%d", value);
    savePref(name, buf);
}

int loadPrefInt(const WCHAR *name, int *value, int minVal) {
    WCHAR buf[128];
    if (!GetPrivateProfileStringW(L"UniExtract Preferences", name, L"#Error#", buf, COUNT_OF(buf), g_app.prefs) ||
        wcscmp(buf, L"#Error#") == 0) {
        Cout(L"Failed to read option %s", name);
        savePrefInt(name, *value);
        return 0;
    }
    int v = (int)wcstol(buf, NULL, 10);
    if (v < minVal) v = minVal;
    *value = v;
    Cout(L"Option: %s = %d", name, v);
    return 1;
}

int loadPrefStr(const WCHAR *name, WCHAR *value, size_t cap) {
    WCHAR buf[PATHBUF];
    if (!GetPrivateProfileStringW(L"UniExtract Preferences", name, L"#Error#", buf, COUNT_OF(buf), g_app.prefs) ||
        wcscmp(buf, L"#Error#") == 0) {
        Cout(L"Failed to read option %s", name);
        savePref(name, value);
        return 0;
    }
    strCopy(value, cap, buf);
    Cout(L"Option: %s = %s", name, value);
    return 1;
}

void readPrefs(void) {
    WCHAR appdata[PATHBUF], globalIni[PATHBUF], userIni[PATHBUF], tmp[PATHBUF];

    if (isAdmin()) Cout(L"Warning: running as admin");

    WCHAR envSettings[PATHBUF];
    pathJoin(globalIni, PATHBUF, g_app.exeDir, L"UniExtract.ini");
    if (GetEnvironmentVariableW(L"UNIEXTRACT_SETTINGS_DIR", envSettings, PATHBUF) > 0 && envSettings[0]) {
        /* explicit settings directory (used by the test suite / portable setups) */
        strCopy(g_app.settingsdir, PATHBUF, envSettings);
        ensureDir(g_app.settingsdir);
        Cout(L"Using settings directory from UNIEXTRACT_SETTINGS_DIR: %s", g_app.settingsdir);
    } else {
        if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) != S_OK) {
            GetEnvironmentVariableW(L"APPDATA", appdata, PATHBUF);
        }
        _snwprintf(g_app.settingsdir, PATHBUF, L"%s\\Bioruebe\\UniExtract", appdata);
        pathJoin(userIni, PATHBUF, g_app.settingsdir, L"UniExtract.ini");

        if (pathExists(userIni)) {
            Cout(L"Using current user's settings");
        } else {
            if (canAccess(globalIni) && hasWriteAccess(globalIni, 0)) {
                Cout(L"Using global settings");
                strCopy(g_app.settingsdir, PATHBUF, g_app.exeDir);
            } else {
                Cout(L"Cannot write to %s, using %%appdata%%", globalIni);
                ensureDir(g_app.settingsdir);
                fileCopyEx(globalIni, userIni, 0);
            }
        }
    }

    pathJoin(g_app.prefs, PATHBUF, g_app.settingsdir, L"UniExtract.ini");
    pathJoin(g_app.batchQueue, PATHBUF, g_app.settingsdir, L"batch.queue");
    pathJoin(g_app.logdir, PATHBUF, g_app.settingsdir, L"log\\");
    pathJoin(g_app.userDefDir, PATHBUF, g_app.settingsdir, L"def\\");
    strCopy(g_app.aDefDirs[0], PATHBUF, g_app.userDefDir);
    strCopy(g_app.aDefDirs[1], PATHBUF, g_app.defdir);
    g_app.aDefDirCount = 2;
    pathJoin(g_app.fileScanLogFile, PATHBUF, g_app.logdir, L"filescan.txt");
    pathJoin(g_app.sPasswordFile, PATHBUF, g_app.settingsdir, L"passwords.txt");

    loadPrefStr(L"language", g_app.language, COUNT_OF(g_app.language));
    if (loadPrefStr(L"batchqueue", tmp, PATHBUF)) {
        pathFull(tmp, g_app.batchQueue, PATHBUF);
        /* _PathFull(tmp, settingsdir) resolves relative to settingsdir */
        if (pathIsRelative(tmp)) {
            pathJoin(g_app.batchQueue, PATHBUF, g_app.settingsdir, tmp);
            pathFull(g_app.batchQueue, g_app.batchQueue, PATHBUF);
        }
    }
    if (loadPrefStr(L"filescanlogfile", tmp, PATHBUF)) {
        if (pathIsRelative(tmp)) {
            pathJoin(g_app.fileScanLogFile, PATHBUF, g_app.settingsdir, tmp);
            pathFull(g_app.fileScanLogFile, g_app.fileScanLogFile, PATHBUF);
        } else {
            strCopy(g_app.fileScanLogFile, PATHBUF, tmp);
        }
    }
    loadPrefInt(L"batchenabled", &g_app.batchEnabled, 0);
    loadPrefInt(L"history", &g_app.history, -1);
    loadPrefInt(L"appendext", &g_app.appendext, -1);
    loadPrefInt(L"warnexecute", &g_app.bOptWarnExecute, -1);
    loadPrefInt(L"notrayicon", &g_app.bOptNoTrayIcon, -1);
    loadPrefInt(L"nostatusbox", &g_app.bOptNoStatusBox, -1);
    if (!g_app.bOptNoStatusBox) loadPrefInt(L"hidestatusboxiffullscreen", &g_app.bOptHideStatusBoxIfFullscreen, -1);
    loadPrefInt(L"openfolderafterextr", &g_app.bOptOpenOutDir, -1);
    loadPrefInt(L"deletesourcefile", &g_app.eOptDeleteSourceFile, -1);
    loadPrefInt(L"freespacecheck", &g_app.bOptCheckFreeSpace, -1);

    loadPrefInt(USTATUS_TIMEOUT, &g_app.Timeout, -1);
    g_app.Timeout *= 1000;
    if (g_app.Timeout < 10000) g_app.Timeout = 60000;

    loadPrefInt(L"keepoutputdir", &g_app.bOptLockOutputDirectory, -1);
    loadPrefInt(L"keepopen", &g_app.bOptKeepOpen, -1);
    loadPrefInt(L"log", &g_app.bOptCreateLog, -1);
    loadPrefInt(L"extract", &g_app.extract, -1);
    loadPrefInt(L"unicodecheck", &g_app.checkUnicode, -1);
    loadPrefInt(L"extractvideotrack", &g_app.bOptExtractVideo, -1);
    loadPrefInt(L"silentmode", &g_app.silentmode, -1);
    loadPrefInt(L"storeguiposition", &g_app.bOptRememberGuiSizePosition, -1);
    loadPrefInt(L"cleanup", &g_app.iCleanup, -1);

    if (g_app.bOptRememberGuiSizePosition) {
        loadPrefInt(L"posx", &g_app.iOptGuiPosX, -1);
        loadPrefInt(L"posy", &g_app.iOptGuiPosY, -1);
        loadPrefInt(L"GuiWidth", &g_app.iOptGuiWidth, -1);
        loadPrefInt(L"GuiHeight", &g_app.iOptGuiHeight, -1);
    }

    loadPrefInt(L"addassocenabled", &g_app.addassocenabled, -1);
    loadPrefStr(L"addassoc", g_app.addassoc, COUNT_OF(g_app.addassoc));
    loadPrefInt(L"addassocallusers", &g_app.addassocallusers, -1);
    loadPrefInt(L"topmost", &g_app.iTopmost, -1);
    if (g_app.iTopmost) g_app.iTopmost = WS_EX_TOPMOST;

    loadPrefInt(L"updateinterval", &g_app.iOptUpdateInterval, -1);
    if (g_app.iOptUpdateInterval < 1) g_app.iOptUpdateInterval = 1;
    loadPrefStr(L"lastupdate", g_app.lastupdate, COUNT_OF(g_app.lastupdate));
    loadPrefStr(L"ID", g_app.sOptGuid, COUNT_OF(g_app.sOptGuid));
    loadPrefInt(L"nightlyupdates", &g_app.bOptNightlyUpdates, -1);
    if (g_app.bOptNightlyUpdates == 1) strCopy(g_app.sUpdateURL, COUNT_OF(g_app.sUpdateURL), URL_UPDATE_NIGHTLY);

    if (!hasTranslation(g_app.language)) {
        WCHAR eng[64] = { 0 };
        LANGID langId = GetSystemDefaultUILanguage();
        if (GetLocaleInfoW(langId, LOCALE_SENGLANGUAGE, eng, COUNT_OF(eng)) == 0 || !hasTranslation(eng)) {
            strCopy(eng, COUNT_OF(eng), osLanguageName());
        }
        if (!hasTranslation(eng)) strCopy(eng, COUNT_OF(eng), L"English");
        strCopy(g_app.language, COUNT_OF(g_app.language), eng);
        Cout(L"Language set to %s", g_app.language);
        savePref(L"language", g_app.language);
    }

    WCHAR cwd[PATHBUF];
    GetCurrentDirectoryW(PATHBUF, cwd);
    Cout(L"Program directory: %s", g_app.exeDir);
    Cout(L"Working directory: %s", cwd);
    Cout(L"Finished loading preferences from file %s", g_app.prefs);
}

void writePrefs(void) {
    Cout(L"Saving preferences");
    savePrefInt(L"history", g_app.history);
    savePref(L"language", g_app.language);
    savePrefInt(L"appendext", g_app.appendext);
    savePrefInt(L"warnexecute", g_app.bOptWarnExecute);
    savePrefInt(L"notrayicon", g_app.bOptNoTrayIcon);
    savePrefInt(L"nostatusbox", g_app.bOptNoStatusBox);
    savePrefInt(L"hidestatusboxiffullscreen", g_app.bOptHideStatusBoxIfFullscreen);
    savePrefInt(L"openfolderafterextr", g_app.bOptOpenOutDir);
    savePrefInt(L"deletesourcefile", g_app.eOptDeleteSourceFile);
    savePrefInt(L"freespacecheck", g_app.bOptCheckFreeSpace);
    savePrefInt(L"unicodecheck", g_app.checkUnicode);
    savePrefInt(L"log", g_app.bOptCreateLog);
    savePrefInt(L"extractvideotrack", g_app.bOptExtractVideo);
    savePrefInt(L"storeguiposition", g_app.bOptRememberGuiSizePosition);
    savePrefInt(L"updateinterval", g_app.iOptUpdateInterval);
    savePrefInt(L"nightlyupdates", g_app.bOptNightlyUpdates);
    savePrefInt(L"cleanup", g_app.iCleanup);
    savePrefInt(L"topmost", g_app.iTopmost > 0 ? 1 : 0);
}

void readHist(const WCHAR *section, StrBuf *out) {
    sbClear(out);
    for (int i = 0; i < 10; ++i) {
        WCHAR key[16], val[PATHBUF];
        _snwprintf(key, COUNT_OF(key), L"%d", i);
        iniRead(g_app.prefs, section, key, L"", val, PATHBUF);
        if (val[0]) {
            if (out->len) sbAppendChar(out, L'|');
            sbAppend(out, val);
        }
    }
}

void writeHist(const WCHAR *section, const WCHAR *newVal) {
    StrBuf hist;
    sbInit(&hist);
    readHist(section, &hist);
    iniWrite(g_app.prefs, section, L"0", newVal);
    if (hist.len == 0) { sbFree(&hist); return; }

    WCHAR *copy = _wcsdup(sbStr(&hist));
    WCHAR *ctx = NULL;
    WCHAR *tok = wcstok(copy, L"|", &ctx);
    int i = 1;
    while (tok && i <= 9) {
        if (wcscmp(tok, newVal) == 0) {
            WCHAR key[16];
            _snwprintf(key, COUNT_OF(key), L"%d", i);
            iniDeleteKey(g_app.prefs, section, key);
        } else {
            WCHAR key[16];
            _snwprintf(key, COUNT_OF(key), L"%d", i);
            iniWrite(g_app.prefs, section, key, tok);
        }
        i++;
        tok = wcstok(NULL, L"|", &ctx);
    }
    free(copy);
    sbFree(&hist);
}

int getLastOutdir(WCHAR *out, size_t cap) {
    WCHAR val[PATHBUF];
    iniRead(g_app.prefs, HISTORY_DIR, L"0", L"", val, PATHBUF);
    if (val[0]) { strCopy(out, cap, val); return 1; }
    return 0;
}

