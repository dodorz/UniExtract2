/* Universal Extractor 2 - C/WinAPI port: filesystem helpers, plugins, prompts */
#include "app.h"

/* ---------------- filename / output directory ---------------- */
void filenameParse(const WCHAR *f) {
    if (!f || !*f) return;
    WCHAR full[PATHBUF];
    pathFull(f, full, PATHBUF);
    strCopy(g_app.file, PATHBUF, full);

    pathDirName(full, g_app.filedir, PATHBUF);
    strCopy(g_app.filename, PATHBUF, pathFileName(full));
    strCopy(g_app.filenamefull, PATHBUF, g_app.filename);

    WCHAR *dot = wcsrchr(g_app.filename, L'.');
    if (dot) {
        strCopy(g_app.fileext, COUNT_OF(g_app.fileext), dot + 1);
        CharLowerW(g_app.fileext);
        *dot = 0;
        _snwprintf(g_app.initoutdir, PATHBUF, L"%s\\%s", g_app.filedir, g_app.filename);
        if (strContains(g_app.filename, L".") && pathExists(g_app.initoutdir) && !pathIsDirectory(g_app.initoutdir)) {
            WCHAR tmp[PATHBUF];
            strCopy(tmp, PATHBUF, g_app.filename);
            for (WCHAR *p = tmp; *p; ++p) if (*p == L'.') *p = L'_';
            _snwprintf(g_app.initoutdir, PATHBUF, L"%s\\%s", g_app.filedir, tmp);
        }
    } else {
        g_app.fileext[0] = 0;
        _snwprintf(g_app.initoutdir, PATHBUF, L"%s\\%s_%s", g_app.filedir, g_app.filename, langGet(L"TERM_UNPACKED"));
    }
}

void validateOutputDirectory(void) {
    if (!g_app.outdir[0]) {
        /* no destination given on the command line: use the default
           subdirectory next to the input file (same as the GUI default) */
        strCopy(g_app.outdir, PATHBUF, g_app.initoutdir);
    } else if (strEqI(g_app.outdir, L"/sub")) {
        strCopy(g_app.outdir, PATHBUF, g_app.initoutdir);
    } else if (strEqI(g_app.outdir, L"/last")) {
        WCHAR last[PATHBUF];
        if (getLastOutdir(last, PATHBUF)) {
            strCopy(g_app.outdir, PATHBUF, last);
        } else {
            guiMessage(MB_ICONWARNING, APP_TITLE, langGet2(L"NO_HISTORY", g_app.file, langGet(L"PREFS_HISTORY_LABEL")));
            terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
        }
    } else if (g_app.outdir[1] != L':') {
        if (g_app.outdir[0] == L'\\' && g_app.outdir[1] != L'\\') {
            WCHAR drive[3] = { g_app.filedir[0], g_app.filedir[1], 0 };
            WCHAR rest[PATHBUF];
            strCopy(rest, PATHBUF, g_app.outdir);
            _snwprintf(g_app.outdir, PATHBUF, L"%s%s", drive, rest);
        } else if (!(g_app.outdir[0] == L'\\' && g_app.outdir[1] == L'\\')) {
            WCHAR tmp[PATHBUF];
            _snwprintf(tmp, PATHBUF, L"%s\\%s", g_app.filedir, g_app.outdir);
            pathFull(tmp, g_app.outdir, PATHBUF);
        }
    }
    size_t l = wcslen(g_app.outdir);
    if (l && g_app.outdir[l - 1] == L'/') g_app.outdir[l - 1] = 0;
    l = wcslen(g_app.outdir);
    if (l && g_app.outdir[l - 1] != L'\\') { g_app.outdir[l] = L'\\'; g_app.outdir[l + 1] = 0; }
    Cout(L"Output directory: %s", g_app.outdir);
}

const WCHAR *getFileName(void) {
    return g_app.iUnicodeMode ? g_app.sUnicodeName : g_app.filename;
}

void createOutdir(void) {
    if (pathExists(g_app.outdir)) {
        if (!pathIsDirectory(g_app.outdir)) terminateApp(USTATUS_INVALIDDIR, g_app.outdir, L"", L"");
        g_app.hasDirmtime = getFileTimeWrite(g_app.outdir, &g_app.dirmtime);
        if (!canAccess(g_app.outdir)) terminateApp(USTATUS_INVALIDDIR, g_app.outdir, L"", L"");
    } else {
        if (!ensureDir(g_app.outdir)) terminateApp(USTATUS_INVALIDDIR, g_app.outdir, L"", L"");
        g_app.createdir = 1;
    }
}

void tempDirName(const WCHAR *dir, int len, WCHAR *out, size_t cap) {
    for (int tries = 0; tries < 1000; ++tries) {
        WCHAR name[64];
        randomName(name, len, 1);
        _snwprintf(out, cap, L"%s\\%s\\", dir, name);
        if (!pathExists(out)) {
            Cout(L"Using temporary directory %s", out);
            return;
        }
    }
}

/* ---------------- moving files ---------------- */
int movePath(const WCHAR *src, const WCHAR *dst, int flags, int bIsFolder) {
    WCHAR s[PATHBUF], d[PATHBUF];
    strCopy(s, PATHBUF, src);
    pathRemoveTrailingSep(s);
    strCopy(d, PATHBUF, dst ? dst : L"");
    size_t dl = wcslen(d);
    if (dl > 0 && d[dl - 1] == L'\\') {
        /* destination is a directory: create it if needed and append the source name,
           MoveFileEx does not accept a directory with trailing backslash as target */
        ensureDir(d);
        pathJoin(d, PATHBUF, d, pathFileName(s));
    }
    Cout(L"Moving %s %s to %s", bIsFolder ? L"directory" : L"file", s, d);

    if (!pathExists(s)) {
        Cout(L"Error: input file does not exist");
        return 0;
    }
    if (bIsFolder) {
        if (dirMoveEx(s, d, flags)) return 1;
    } else {
        if (fileMoveEx(s, d, flags)) return 1;
    }
    Cout(L"Failed to move %s, retrying", bIsFolder ? L"directory" : L"file");
    Sleep(bIsFolder ? 100 : 50);
    if (fileMoveEx(s, d, flags | 1)) return 1;
    Cout(L"Failed again, error %lu", GetLastError());
    return 0;
}

void moveFiles(const WCHAR *source, const WCHAR *dest, int force, const WCHAR *omit, int removeSourceDir, int bShowStatus) {
    Cout(L"Moving files from %s to %s", source, dest);
    if (bShowStatus) {
        WCHAR msg[PATHBUF + 64];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s", langGet(L"MOVING_FILE"), dest);
        showTrayMessageBox(msg);
    }
    ensureDir(dest);

    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, source, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        if (bShowStatus) deleteTrayMessageBox();
        return;
    }
    int count = 0, errors = 0;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (omit && strContains(omit, fd.cFileName)) continue;
        count++;
        WCHAR progress[64];
        _snwprintf(progress, COUNT_OF(progress), L"%s %d", langGet(L"TERM_FILE"), count);
        setTrayMessageBoxText(progress);

        WCHAR src[PATHBUF], dst[PATHBUF];
        pathJoin(src, PATHBUF, source, fd.cFileName);
        pathJoin(dst, PATHBUF, dest, fd.cFileName);
        if (pathIsDirectory(src)) {
            if (!dirMoveEx(src, dst, 1)) { errors++; Cout(L"Failed to move directory %s", fd.cFileName); }
        } else {
            if (pathExists(dst) && !force) {
                /* AutoIt FileMove without overwrite fails */
                if (!fileMoveEx(src, dst, 0)) { errors++; Cout(L"Failed to move file %s", fd.cFileName); }
            } else {
                if (!fileMoveEx(src, dst, force ? 1 : 0)) { errors++; Cout(L"Failed to move file %s", fd.cFileName); }
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    if (errors > 0) {
        WCHAR w[128];
        _snwprintf(w, COUNT_OF(w), L"%d", errors);
        addWarning(langGet1(L"WARN_MOVE_FAILED", w));
    }
    if (bShowStatus) deleteTrayMessageBox();
    if (removeSourceDir) {
        if (omit && *omit) RemoveDirectoryW(source);
        else if (errors < 1) RemoveDirectoryW(source);
        else RemoveDirectoryW(source);
    }
}

/* ---------------- search helpers ---------------- */
int fileSearchFirst(const WCHAR *path, const WCHAR *mask, WCHAR *out, size_t cap) {
    Cout(L"Searching %s in %s", mask, path);
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, path, mask);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
        ok = FindNextFileW(h, &fd) != 0;
    }
    FindClose(h);
    if (!ok) return 0;
    pathJoin(out, cap, path, fd.cFileName);
    Cout(L"-> %s", out);
    return 1;
}

int fileSearchFirstMultiExt(const WCHAR *path, const WCHAR *mask, const WCHAR *exts, WCHAR *out, size_t cap) {
    WCHAR *copy = _wcsdup(exts);
    WCHAR *ctx = NULL;
    WCHAR *tok = wcstok(copy, L";", &ctx);
    int found = 0;
    while (tok) {
        WCHAR pattern[PATHBUF];
        _snwprintf(pattern, PATHBUF, L"%s.%s", mask, tok);
        if (fileSearchFirst(path, pattern, out, cap)) { found = 1; break; }
        tok = wcstok(NULL, L";", &ctx);
    }
    free(copy);
    return found;
}

void returnFiles(const WCHAR *dir, StrBuf *out) {
    sbClear(out);
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (out->len) sbAppendChar(out, L'|');
        sbAppend(out, fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void createRenamedCopy(const WCHAR *ext) {
    Cout(L"Creating copy with extension .%s", ext);
    promptBox(MB_ICONINFORMATION | MB_OKCANCEL, L"FILE_COPY", 1, g_app.file);
    WCHAR prefix[PATHBUF], dotExt[64], tmp[PATHBUF];
    _snwprintf(prefix, PATHBUF, L"%s_", g_app.filename);
    _snwprintf(dotExt, COUNT_OF(dotExt), L".%s", ext);
    pathTempFile(g_app.filedir, prefix, dotExt, tmp, PATHBUF);
    if (!fileCopyEx(g_app.file, tmp, 1)) return;
    strCopy(g_app.file, PATHBUF, tmp);
    filenameParse(g_app.file);
    g_app.eOptDeleteSourceFile = OPTION_DELETE;
}

static void appendExtRec(const WCHAR *dir) {
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        WCHAR full[PATHBUF];
        pathJoin(full, PATHBUF, dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) appendExtRec(full);
        else renameWithTridExtension(full, 1);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void appendExtensions(const WCHAR *path) {
    Cout(L"Adding file extensions");
    appendExtRec(path);
}

static void renameBase64Rec(const WCHAR *path) {
    Cout(L"Renaming files in directory %s", path);
    Sleep(200);
    WCHAR pattern[PATHBUF];
    pathJoin(pattern, PATHBUF, path, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    WCHAR **names = NULL;
    int count = 0, cap = 0;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (count >= cap) { cap = cap ? cap * 2 : 16; names = (WCHAR **)realloc(names, cap * sizeof(WCHAR *)); }
        names[count++] = _wcsdup(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    for (int i = 0; i < count; ++i) {
        if (strEqI(names[i], L"empty.empty")) {
            WCHAR full[PATHBUF];
            pathJoin(full, PATHBUF, path, names[i]);
            fileDeleteRetry(full, 0);
            free(names[i]);
            continue;
        }
        WCHAR newName[PATHBUF];
        base64DecodeUtf16(names[i], newName, PATHBUF);
        if (!newName[0]) { free(names[i]); continue; }
        WCHAR src[PATHBUF], dst[PATHBUF];
        pathJoin(src, PATHBUF, path, names[i]);
        pathJoin(dst, PATHBUF, path, newName);
        int isFolder = pathIsDirectory(src);
        if (movePath(src, dst, 0, isFolder)) {
            if (isFolder) {
                WCHAR sub[PATHBUF];
                _snwprintf(sub, PATHBUF, L"%s\\", dst);
                renameBase64Rec(sub);
            }
        }
        free(names[i]);
    }
    free(names);
}

void renameBase64PathNames(const WCHAR *path) {
    renameBase64Rec(path);
}

/* ---------------- plugins / dependencies ---------------- */
int hasPlugin(const WCHAR *plugin, int returnFail) {
    WCHAR name[PATHBUF];
    strCopy(name, PATHBUF, plugin);
    /* remove quotes */
    WCHAR *w = name;
    for (const WCHAR *r = name; *r; ++r) if (*r != L'"') *w++ = *r;
    *w = 0;

    Cout(L"Searching for plugin %s", name);
    if (pathExists(name)) return 1;
    if (pathIsRelative(name)) {
        WCHAR full[PATHBUF];
        pathJoin(full, PATHBUF, g_app.bindir, name);
        if (pathExists(full)) return 1;
        pathJoin(full, PATHBUF, g_app.archdir, name);
        if (pathExists(full)) return 1;
    }
    Cout(L"Plugin not found");
    if (returnFail) return 0;
    if (g_app.silentmode) terminateApp(USTATUS_MISSINGEXE, g_app.file, name, name);
    return 0;
}

int hasFFMPEG(void) {
    WCHAR ffmpeg[PATHBUF];
    pathJoin(ffmpeg, PATHBUF, g_app.archdir, L"ffmpeg.exe");
    if (hasPlugin(ffmpeg, 1)) return 1;
    if (g_app.silentmode) terminateApp(USTATUS_MISSINGEXE, g_app.filenamefull, L"FFmpeg", L"FFmpeg");
    guiMessage(MB_ICONWARNING, APP_TITLE, langGet2(L"FFMPEG_NEEDED", g_app.filenamefull, langGet(L"TERM_DOWNLOAD")));
    return 0;
}

int hasNetFramework(const WCHAR *version, int bTerminate) {
    Cout(L"Searching for .NET Framework %s", version);
    double want = wcstod(version, NULL);
    HKEY root = HKEY_LOCAL_MACHINE;
    REGSAM sam = KEY_READ | (g_app.reg64 ? KEY_WOW64_64KEY : 0);
    HKEY hNdp;
    if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP", 0, sam, &hNdp) == ERROR_SUCCESS) {
        WCHAR sub[256];
        for (DWORD idx = 0; RegEnumKeyW(hNdp, idx, sub, COUNT_OF(sub)) == ERROR_SUCCESS; ++idx) {
            if (sub[0] != L'v') continue;
            HKEY hVer;
            if (RegOpenKeyExW(hNdp, sub, 0, KEY_READ | sam, &hVer) == ERROR_SUCCESS) {
                WCHAR vbuf[64] = { 0 };
                if (regReadStr(HKEY_LOCAL_MACHINE, L"", L"", vbuf, 0)) { /* no-op */ }
                DWORD type = 0, bytes = sizeof(vbuf);
                if (RegQueryValueExW(hVer, L"Version", NULL, &type, (BYTE *)vbuf, &bytes) == ERROR_SUCCESS && vbuf[0]) {
                    if (wcstod(vbuf, NULL) >= want) { RegCloseKey(hVer); RegCloseKey(hNdp); return 1; }
                } else {
                    WCHAR sub2[256];
                    for (DWORD i2 = 0; RegEnumKeyW(hVer, i2, sub2, COUNT_OF(sub2)) == ERROR_SUCCESS; ++i2) {
                        HKEY hSub;
                        if (RegOpenKeyExW(hVer, sub2, 0, KEY_READ | sam, &hSub) == ERROR_SUCCESS) {
                            WCHAR vb2[64] = { 0 };
                            DWORD t2 = 0, b2 = sizeof(vb2);
                            if (RegQueryValueExW(hSub, L"Version", NULL, &t2, (BYTE *)vb2, &b2) == ERROR_SUCCESS && vb2[0]) {
                                if (wcstod(vb2, NULL) >= want) { RegCloseKey(hSub); RegCloseKey(hVer); RegCloseKey(hNdp); return 1; }
                            }
                            RegCloseKey(hSub);
                        }
                    }
                }
                RegCloseKey(hVer);
            }
        }
        RegCloseKey(hNdp);
    }
    if (bTerminate) {
        WCHAR msg[128];
        _snwprintf(msg, COUNT_OF(msg), L".Net Framework %s", version);
        terminateApp(USTATUS_MISSINGEXE, g_app.file, msg, NULL);
    }
    return 0;
}

int hasFreeSpace(const WCHAR *path, double modifier) {
    if (!g_app.bOptCheckFreeSpace) return 1;
    WCHAR probe[PATHBUF];
    strCopy(probe, PATHBUF, path);
    while (!pathIsDirectory(probe)) {
        WCHAR *slash = wcsrchr(probe, L'\\');
        if (!slash || slash == probe) break;
        *slash = 0;
    }
    double freeMB = 0, fileMB = 0;
    driveFreeMB(probe, &freeMB);
    fileGetSizeMB(g_app.file, &fileMB);
    double needed = fileMB * modifier;
    if (freeMB >= needed) return 1;

    WCHAR s1[128], s2[128], s3[128];
    _snwprintf(s1, COUNT_OF(s1), L"%.2f", freeMB);
    _snwprintf(s2, COUNT_OF(s2), L"%.2f", needed);
    _snwprintf(s3, COUNT_OF(s3), L"%.2f", freeMB > needed ? freeMB - needed : needed - freeMB);
    WCHAR drive[2] = { probe[0], 0 };
    Cout(L"Not enough free space available: %s MB, needed: %s MB, difference: %s MB.", s1, s2, s3);
    WCHAR msg[512];
    _snwprintf(msg, COUNT_OF(msg), L"%s", langGet4(L"NO_FREE_SPACE", drive, s1, s2, s3));
    if (g_app.silentmode) terminateApp(USTATUS_FAILED, g_app.filenamefull, USTATUS_NOFREESPACE, msg);
    int r = MessageBoxW(NULL, msg, APP_NAME, MB_ICONWARNING | MB_ABORTRETRYIGNORE);
    if (r == IDRETRY) return hasFreeSpace(probe, modifier);
    if (r == IDABORT) {
        if (g_app.createdir) RemoveDirectoryW(g_app.outdir);
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    }
    return 1;
}

void warnExecute(const WCHAR *command, StrBuf *out) {
    if (g_app.bOptWarnExecute && !guiWarnExecute()) {
        if (g_app.createdir) RemoveDirectoryW(g_app.outdir);
        terminateApp(USTATUS_SILENT, NULL, NULL, NULL);
    }
    if (out) sbAppend(out, command);
}

/* ---------------- prompts ---------------- */
int promptBox(UINT flags, const WCHAR *msgKey, int nargs, ...) {
    if (g_app.silentmode) {
        Cout(L"Assuming yes to message %s", msgKey);
        return 1;
    }
    WCHAR msg[4096];
    strCopy(msg, COUNT_OF(msg), langGet(msgKey));
    va_list ap;
    va_start(ap, nargs);
    for (int i = 0; i < nargs; ++i) {
        const WCHAR *arg = va_arg(ap, const WCHAR *);
        WCHAR ph[8];
        _snwprintf(ph, COUNT_OF(ph), L"%%%d", i + 1);
        if (arg) {
            /* replace %N */
            WCHAR *p = msg;
            while ((p = wcsstr(p, ph)) != NULL) {
                size_t tail = wcslen(p + wcslen(ph));
                size_t rl = wcslen(arg);
                size_t used = (size_t)(p - msg);
                if (used + rl + tail + 1 >= COUNT_OF(msg)) break;
                memmove(p + rl, p + wcslen(ph), (tail + 1) * sizeof(WCHAR));
                memcpy(p, arg, rl * sizeof(WCHAR));
                p += rl;
            }
        }
    }
    va_end(ap);
    int r = MessageBoxW(NULL, msg, APP_TITLE, flags);
    return (r == IDOK || r == IDYES) ? 1 : 0;
}

/* ---------------- log evaluation ---------------- */
void parseWarnings(const WCHAR *log) {
    Cout(L"Searching for warnings");
    const WCHAR *p = wcsstr(log, L"WARNINGS:\r\n");
    if (p) {
        p += 11;
        const WCHAR *e = wcsstr(p, L"\r\n");
        WCHAR buf[1024];
        size_t len = e ? (size_t)(e - p) : wcslen(p);
        if (len >= COUNT_OF(buf)) len = COUNT_OF(buf) - 1;
        memcpy(buf, p, len * sizeof(WCHAR));
        buf[len] = 0;
        addWarning(buf);
    }
    const WCHAR *line = wcsstr(log, L" - checksum error");
    if (line) {
        const WCHAR *start = line;
        while (start > log && start[-1] != L'\n') --start;
        const WCHAR *end = wcsstr(line, L"\r\n");
        WCHAR buf[1024];
        size_t len = end ? (size_t)(end - start) : wcslen(start);
        if (len >= COUNT_OF(buf)) len = COUNT_OF(buf) - 1;
        memcpy(buf, start, len * sizeof(WCHAR));
        buf[len] = 0;
        addWarning(buf);
    }
    const WCHAR *ow = wcsstr(log, L"Open WARNING: ");
    if (ow) {
        ow += 14;
        const WCHAR *e = wcsstr(ow, L"\r\n");
        WCHAR buf[1024];
        size_t len = e ? (size_t)(e - ow) : wcslen(ow);
        if (len >= COUNT_OF(buf)) len = COUNT_OF(buf) - 1;
        memcpy(buf, ow, len * sizeof(WCHAR));
        buf[len] = 0;
        addWarning(buf);
    }
}

static const WCHAR *lastLineOf(const WCHAR *s) {
    const WCHAR *p = strLastChar(s, L'\n');
    return p ? p + 1 : s;
}

void evaluateLog(const WCHAR *log) {
    if (!log) return;
    parseWarnings(log);
    Cout(L"Reading log file");
    if (strContains(log, L"Wrong password?") || strContains(log, L"The specified password is incorrect.") ||
        strContains(log, L"Incorrect password for") || strContains(log, L"Archive encrypted.") ||
        strContains(log, L"Corrupt file or wrong password") || strContains(log, L"ERROR: Wrong password") ||
        strContains(lastLineOf(log), L"Enter password")) {
        Cout(L"Invalid password");
        g_app.success = RESULT_FAILED;
    } else if (strContains(log, L"Break signaled") || strContains(log, L"Program aborted") || strContains(log, L"User break")) {
        Cout(L"Cancelled by user");
        g_app.success = RESULT_CANCELED;
    } else if (strContains(log, L"There is not enough space on the disk") ||
               strContains(log, L"[x] There is not enough space in working directory. Unpacking would most likely fail!")) {
        g_app.success = RESULT_NOFREESPACE;
    } else if (strContains(log, L"You need to start extraction from a previous volume") ||
               strContains(log, L"Unavailable start of archive") || strContains(log, L"Missing volume") ||
               strContains(log, L"Cannot find volume")) {
        Cout(L"Missing part");
        g_app.success = RESULT_FAILED;
    } else if (strContains(log, L"Everything is Ok") || strContains(log, L"0 failed") || strContains(log, L"All files OK") ||
               strContains(log, L"All OK") || strContains(log, L"done.") || strContains(log, L"Done ...") ||
               strContains(log, L": done") || strContains(log, L"Result:\tSuccessful, errorcode 0") ||
               strContains(log, L"... Successful") || strContains(log, L"Extract files [ ") ||
               strContains(log, L"Done; file is OK") || strContains(log, L"Successfully extracted to") ||
               strContains(log, L"[+] Finished!")) {
        Cout(L"Success evaluation passed");
        g_app.success = RESULT_SUCCESS;
    } else if (strContains(log, L"err code(") || strContains(log, L"stacktrace") || strContains(log, L"Write error: ") ||
               (strContains(log, L"Cannot create") && strContains(log, L"No files to extract")) ||
               strContains(log, L"Archives with Errors: 1") || strContains(log, L"ERROR: Wrong tag in package") ||
               strContains(log, L"unzip:  cannot find") || strContains(log, L"Open ERROR: Can not open the file as") ||
               strContains(log, L"Open ERROR: Cannot open the file as") || strContains(log, L"Cannot open the file as") ||
               strContains(log, L"Is not archive") || strContains(log, L"Error: System.Exception:") ||
               strContains(log, L"unknown WISE-version -> contact author") || strContains(log, L"Critical error:") ||
               strContains(log, L"[ERROR] ") || strContains(log, L"MainHeaderNotFoundError") || strContains(log, L"*** ERROR:") ||
               strContains(log, L"Expected section name \".enigma2\"")) {
        g_app.success = RESULT_FAILED;
    } else if (strContains(log, L"already exists.") || strContains(log, L"Overwrite")) {
        Cout(L"At least one output file already existed");
        g_app.success = RESULT_SUCCESS;
    }
}

/* ---------------- unicode input file handling ---------------- */
static int isAsciiPrintable(const WCHAR *s) {
    for (; *s; ++s) {
        if (*s < 32 || *s > 126) return 0;
    }
    return 1;
}

static int isMultipartName(const WCHAR *name) {
    /* (.*?\.part)(\d+\.rar) | (.*?\.7z.)(\d{3}) | (.*?\.r)((\d{2})|ar) */
    WCHAR low[PATHBUF];
    strCopy(low, PATHBUF, name);
    CharLowerW(low);
    const WCHAR *part = wcsstr(low, L".part");
    if (part) {
        const WCHAR *q = part + 5;
        while (*q && iswdigit(*q)) ++q;
        if (q > part + 5 && strEqI(q, L".rar")) return 1;
    }
    size_t l = wcslen(low);
    if (l > 4 && iswdigit(low[l - 1]) && iswdigit(low[l - 2]) && iswdigit(low[l - 3])) {
        if (l >= 4 && low[l - 4] == L'.') return 1;
    }
    const WCHAR *r = strLastChar(low, L'.');
    if (r) {
        if (strEqI(r, L".rar") || strEqI(r, L".r00") || strEqI(r, L".r01")) return 1;
        if (r[1] == L'r' && iswdigit(r[2]) && iswdigit(r[3]) && r[4] == 0) return 1;
    }
    return 0;
}

void moveInputFileIfNecessary(void) {
    int isUnc = pathIsUNC(g_app.file);
    WCHAR newPath[PATHBUF] = { 0 };
    int needMove = 0;

    if (g_app.checkUnicode && (!isAsciiPrintable(g_app.file) || strStartsWith(g_app.filename, L"--"))) {
        Cout(L"File name seems to be unicode");
        needMove = 1;
        if (isAsciiPrintable(g_app.filedir)) {
            WCHAR prefix[PATHBUF], dotExt[64];
            _snwprintf(prefix, PATHBUF, L"Unicode_");
            if (g_app.fileext[0]) _snwprintf(dotExt, COUNT_OF(dotExt), L".%s", g_app.fileext);
            else dotExt[0] = 0;
            pathTempFile(g_app.filedir, prefix, dotExt, newPath, PATHBUF);
        } else {
            Cout(L"Path seems to be unicode");
            WCHAR tempDir[PATHBUF];
            GetTempPathW(PATHBUF, tempDir);
            pathRemoveTrailingSep(tempDir);
            if (!isAsciiPrintable(tempDir)) {
                Cout(L"Temp directory contains unicode characters: %s", tempDir);
                return;
            }
            if (isAsciiPrintable(g_app.filenamefull)) {
                _snwprintf(newPath, PATHBUF, L"%s\\%s", tempDir, g_app.filenamefull);
            } else {
                WCHAR dotExt[64];
                if (g_app.fileext[0]) _snwprintf(dotExt, COUNT_OF(dotExt), L".%s", g_app.fileext);
                else dotExt[0] = 0;
                pathTempFile(tempDir, L"Unicode_", dotExt, newPath, PATHBUF);
            }
        }
    }
    if (!needMove) {
        if (!isUnc) return;
        WCHAR tempDir[PATHBUF];
        GetTempPathW(PATHBUF, tempDir);
        pathRemoveTrailingSep(tempDir);
        _snwprintf(newPath, PATHBUF, L"%s\\%s", tempDir, g_app.filenamefull);
    }

    int extIsPart = wcslen(g_app.fileext) == 3 && iswdigit(g_app.fileext[0]) &&
                    iswdigit(g_app.fileext[1]) && iswdigit(g_app.fileext[2]);
    if (isMultipartName(g_app.filenamefull) || extIsPart) {
        Cout(L"File seems to be multipart archive, not moving");
        return;
    }

    hasFreeSpace(newPath, 2);
    Cout(L"Renaming \"%s\" to \"%s\"", g_app.filenamefull, newPath);
    {
        WCHAR msg[PATHBUF + 64];
        _snwprintf(msg, COUNT_OF(msg), L"%s\r\n%s", langGet(L"MOVING_FILE"), newPath);
        showTrayMessageBox(msg);
    }
    if (g_app.file[0] == newPath[0]) {
        if (!movePath(g_app.file, newPath, 0, 0)) terminateApp(USTATUS_MOVEFAILED, newPath, NULL, NULL);
        g_app.iUnicodeMode = UNICODE_MOVE;
    } else {
        if (!fileCopyEx(g_app.file, newPath, 0)) terminateApp(USTATUS_MOVEFAILED, newPath, NULL, NULL);
        g_app.iUnicodeMode = UNICODE_COPY;
    }
    Cout(L"Unicode file mode: %d", g_app.iUnicodeMode);
    strCopy(g_app.oldpath, PATHBUF, g_app.file);
    strCopy(g_app.sUnicodeName, PATHBUF, g_app.filename);
    strCopy(g_app.oldoutdir, PATHBUF, g_app.outdir);
    filenameParse(newPath);
    if (!isAsciiPrintable(g_app.outdir)) {
        Cout(L"Output directory seems to be unicode");
        strCopy(g_app.outdir, PATHBUF, g_app.initoutdir);
    }
}

