/* Universal Extractor 2 - C/WinAPI port: process execution helpers */
#include "app.h"

typedef struct {
    HANDLE hPipe;
    HANDLE hProcess;
    HANDLE hThread;
    DWORD  pid;
    StrBuf out;
    int    timedOut;
} ChildProc;

static void quoteFirstToken(const WCHAR *cmd, WCHAR *out, size_t cap) {
    out[0] = 0;
    if (!cmd || !*cmd) return;
    if (cmd[0] == L'"') { strCopy(out, cap, cmd); return; }
    /* find first space; if the token looks like a path/exe, quote it */
    const WCHAR *sp = wcschr(cmd, L' ');
    if (sp) {
        size_t n = (size_t)(sp - cmd);
        WCHAR tok[PATHBUF];
        if (n >= PATHBUF) n = PATHBUF - 1;
        memcpy(tok, cmd, n * sizeof(WCHAR));
        tok[n] = 0;
        if (wcschr(tok, L'\\') || wcschr(tok, L'/') || strContainsI(tok, L".exe")) {
            _snwprintf(out, cap, L"\"%s\"%s", tok, sp);
            return;
        }
    }
    strCopy(out, cap, cmd);
}

int makeCommand(const WCHAR *f, int bUseCmd, WCHAR *out, size_t cap) {
    WCHAR tmp[PATHBUF * 2];
    if (strContainsI(f, g_app.cmdPrefix)) {
        strCopy(out, cap, f);
        return 1;
    }
    if (!strContainsI(f, g_app.bindir)) {
        const WCHAR *sp = wcschr(f, L' ');
        int handled = 0;
        if (sp) {
            size_t n = (size_t)(sp - f);
            WCHAR token[PATHBUF];
            if (n >= PATHBUF) n = PATHBUF - 1;
            memcpy(token, f, n * sizeof(WCHAR));
            token[n] = 0;
            if (bUseCmd) {
                WCHAR probe[PATHBUF];
                pathJoin(probe, PATHBUF, g_app.bindir, token);
                if (pathExists(probe)) {
                    _snwprintf(tmp, COUNT_OF(tmp), L"\"%s%s\"%s", g_app.bindir, token, sp);
                    handled = 1;
                }
            }
        }
        if (!handled) {
            _snwprintf(tmp, COUNT_OF(tmp), L"%s%s", g_app.bindir, f);
        }
    } else {
        strCopy(tmp, COUNT_OF(tmp), f);
    }
    if (bUseCmd) {
        if (tmp[0] == L'"') _snwprintf(out, cap, L"%s\"%s\"", g_app.cmdPrefix, tmp);
        else _snwprintf(out, cap, L"%s%s", g_app.cmdPrefix, tmp);
    } else strCopy(out, cap, tmp);
    return 1;
}

static int spawnChild(const WCHAR *cmdline, const WCHAR *workDir, int showFlag, ChildProc *cp) {
    memset(cp, 0, sizeof(*cp));
    sbInit(&cp->out);

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return 0;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    si.hStdInput = (hNul != INVALID_HANDLE_VALUE) ? hNul : NULL;
    if (showFlag == SW_HIDE) si.wShowWindow = SW_HIDE;
    else if (showFlag == SW_MINIMIZE) si.wShowWindow = SW_SHOWMINNOACTIVE;
    else if (showFlag == SW_SHOW) si.wShowWindow = SW_SHOW;
    else si.wShowWindow = (WORD)showFlag;

    WCHAR *mutableCmd = _wcsdup(cmdline);
    WCHAR quoted[PATHBUF * 2 + 4];
    if (cmdline[0] != L'"') {
        quoteFirstToken(cmdline, quoted, COUNT_OF(quoted));
        free(mutableCmd);
        mutableCmd = _wcsdup(quoted);
    }

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    DWORD creationFlags = (showFlag == SW_HIDE) ? CREATE_NO_WINDOW : 0;
    BOOL ok = CreateProcessW(NULL, mutableCmd, NULL, NULL, TRUE, creationFlags, NULL,
                             (workDir && *workDir) ? workDir : NULL, &si, &pi);
    free(mutableCmd);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    CloseHandle(hWrite);
    if (!ok) {
        CloseHandle(hRead);
        return 0;
    }
    cp->hPipe = hRead;
    cp->hProcess = pi.hProcess;
    cp->hThread = pi.hThread;
    cp->pid = pi.dwProcessId;
    return 1;
}

/* Read all currently available data from pipe into StrBuf; returns 0 when pipe closed */
static int pumpPipe(ChildProc *cp) {
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(cp->hPipe, NULL, 0, NULL, &avail, NULL)) return 0;
        if (avail == 0) {
            DWORD code = 0;
            if (GetExitCodeProcess(cp->hProcess, &code) && code != STILL_ACTIVE) {
                /* drain any remaining bytes */
                char buf[4096];
                DWORD rd = 0;
                while (ReadFile(cp->hPipe, buf, sizeof(buf), &rd, NULL) && rd > 0) {
                    int wlen = MultiByteToWideChar(CP_OEMCP, 0, buf, (int)rd, NULL, 0);
                    WCHAR *wb = (WCHAR *)malloc((size_t)(wlen + 1) * sizeof(WCHAR));
                    if (wb) {
                        MultiByteToWideChar(CP_OEMCP, 0, buf, (int)rd, wb, wlen);
                        wb[wlen] = 0;
                        sbAppendN(&cp->out, wb, (size_t)wlen);
                        free(wb);
                    }
                }
                return 0;
            }
            return 1;
        }
        char buf[4096];
        DWORD toRead = avail > sizeof(buf) ? (DWORD)sizeof(buf) : avail;
        DWORD rd = 0;
        if (!ReadFile(cp->hPipe, buf, toRead, &rd, NULL) || rd == 0) return 0;
        int wlen = MultiByteToWideChar(CP_OEMCP, 0, buf, (int)rd, NULL, 0);
        WCHAR *wb = (WCHAR *)malloc((size_t)(wlen + 1) * sizeof(WCHAR));
        if (wb) {
            MultiByteToWideChar(CP_OEMCP, 0, buf, (int)rd, wb, wlen);
            wb[wlen] = 0;
            sbAppendN(&cp->out, wb, (size_t)wlen);
            free(wb);
        }
    }
}

static void closeChild(ChildProc *cp) {
    if (cp->hPipe && cp->hPipe != INVALID_HANDLE_VALUE) CloseHandle(cp->hPipe);
    if (cp->hProcess) CloseHandle(cp->hProcess);
    if (cp->hThread) CloseHandle(cp->hThread);
    cp->hPipe = cp->hProcess = cp->hThread = NULL;
}

/* Extract 1-based line, negative from end */
static void getLine(const WCHAR *text, int lineNo, WCHAR *out, size_t cap) {
    out[0] = 0;
    if (!text || lineNo == 0) return;
    int total = 0;
    const WCHAR *p = text;
    while (*p) {
        const WCHAR *e = wcschr(p, L'\n');
        total++;
        if (!e) break;
        p = e + 1;
    }
    int target = lineNo > 0 ? lineNo : total + lineNo + 1;
    if (target < 1) target = 1;
    p = text;
    for (int i = 1; i < target && *p; ++i) {
        const WCHAR *e = wcschr(p, L'\n');
        if (!e) { out[0] = 0; return; }
        p = e + 1;
    }
    const WCHAR *e = wcschr(p, L'\n');
    size_t len = e ? (size_t)(e - p) : wcslen(p);
    while (len > 0 && (p[len - 1] == L'\r' || p[len - 1] == L'\n')) len--;
    if (len >= cap) len = cap - 1;
    memcpy(out, p, len * sizeof(WCHAR));
    out[len] = 0;
}

WCHAR *fetchStdout(const WCHAR *cmd, const WCHAR *workDir, int showFlag, int iLine, int bOutput, int bUseCmd, int bMakeCommand) {
    WCHAR fullCmd[PATHBUF * 2];
    if (bMakeCommand) makeCommand(cmd, bUseCmd, fullCmd, COUNT_OF(fullCmd));
    else strCopy(fullCmd, COUNT_OF(fullCmd), cmd);

    if (bOutput) Cout(L"Executing: %s", fullCmd);

    ChildProc cp;
    if (!spawnChild(fullCmd, workDir, showFlag, &cp)) {
        Cout(L"Failed to execute command");
        return _wcsdup(L"");
    }
    g_app.runPid = cp.pid;

    ULONGLONG start = GetTickCount64();
    for (;;) {
        int alive = pumpPipe(&cp);
        if (!alive) break;
        if (GetTickCount64() - start > (ULONGLONG)g_app.Timeout) {
            TerminateProcess(cp.hProcess, 1);
            cp.timedOut = 1;
            break;
        }
        Sleep(5);
    }
    closeChild(&cp);
    g_app.runPid = 0;

    const WCHAR *text = sbStr(&cp.out);
    if (bOutput) Cout(L"%s", text);

    WCHAR *result = NULL;
    if (iLine != 0) {
        WCHAR line[PATHBUF];
        getLine(text, iLine, line, PATHBUF);
        result = _wcsdup(line);
    } else {
        result = _wcsdup(text);
    }
    sbFree(&cp.out);
    return result;
}

int patternSearch(const WCHAR *s) {
    if (!s || !*s) return 0;
    if (!g_app.bOptNoStatusBox) {
        WCHAR buf[128];
        if (strContains(s, L"%")) {
            const WCHAR *p = s + wcslen(s);
            while (p > s && *p != L'%') --p;
            /* find last number before % */
            const WCHAR *q = p;
            while (q > s && (iswdigit(q[-1]) || q[-1] == L' ' || q[-1] == L'.' || q[-1] == L',')) --q;
            int n = 0;
            while (*q && iswdigit(*q)) { n = n * 10 + (*q - L'0'); q++; }
            if (n > 0) {
                _snwprintf(buf, COUNT_OF(buf), L"%d%%", n);
                setTrayMessageBoxText(buf);
                return 1;
            }
        }
        const WCHAR *pat = wcsstr(s, L" on ");
        if (pat) {
            const WCHAR *lb = pat;
            while (lb > s && *lb != L'[') --lb;
            if (*lb == L'[') {
                int a = 0, b = 0;
                if (swscanf_s(lb + 1, L"%d on %d", &a, &b) == 2) {
                    _snwprintf(buf, COUNT_OF(buf), L"%s %d/%d", langGet(L"TERM_FILE"), a, b);
                    setTrayMessageBoxText(buf);
                    return 1;
                }
            }
        }
        const WCHAR *ofp = wcsstr(s, L" of ");
        if (ofp) {
            const WCHAR *q = ofp;
            while (q > s && iswdigit(q[-1])) --q;
            int a = _wtoi(q);
            int b = _wtoi(ofp + 4);
            if (a > 0 && b > 0) {
                _snwprintf(buf, COUNT_OF(buf), L"%s %d/%d", langGet(L"TERM_FILE"), a, b);
                setTrayMessageBoxText(buf);
                return 1;
            }
        }
        const WCHAR *sl = strLastChar(s, L'/');
        if (sl) {
            const WCHAR *q = sl;
            while (q > s && iswdigit(q[-1])) --q;
            if (q < sl) {
                int a = _wtoi(q);
                int b = _wtoi(sl + 1);
                if (a > 0 && b > 0) {
                    _snwprintf(buf, COUNT_OF(buf), L"%s %d/%d", langGet(L"TERM_FILE"), a, b);
                    setTrayMessageBoxText(buf);
                    return 1;
                }
            }
        }
        const WCHAR *hash = strLastChar(s, L'#');
        if (hash) {
            int n = _wtoi(hash + 1);
            if (n > 0) {
                _snwprintf(buf, COUNT_OF(buf), L"%s #%d", langGet(L"TERM_FILE"), n);
                setTrayMessageBoxText(buf);
                return 1;
            }
        }
    }
    return 0;
}

int runProcess(const WCHAR *cmd, const WCHAR *workDir, int showFlag, int bUseCmd, int bUseTee, int bPatternSearch, int bInitialShow, StrBuf *output) {
    WCHAR fullCmd[PATHBUF * 2];
    makeCommand(cmd, bUseCmd, fullCmd, COUNT_OF(fullCmd));
    Cout(L"Executing: %s", fullCmd);
    Cout(L"           with options: showFlag = %d, initialShow = %d, patternSearch = %d, workingdir = %s",
         showFlag, bInitialShow, bPatternSearch, workDir ? workDir : L"");

    ChildProc cp;
    if (!spawnChild(fullCmd, workDir, bInitialShow ? SW_MINIMIZE : showFlag, &cp)) {
        Cout(L"Failed to execute command");
        g_app.success = RESULT_FAILED;
        return 0;
    }
    g_app.runPid = cp.pid;
    Cout(L"Pid: %lu", cp.pid);

    if (!bInitialShow) {
        /* process was already created with showFlag */
    }

    ULONGLONG start = GetTickCount64();
    ULONGLONG lastSizeTime = start;
    __int64 lastSize = -1;
    while (1) {
        int alive = pumpPipe(&cp);
        const WCHAR *state = sbStr(&cp.out);
        if (bUseTee && state && *state) {
            if (strContainsI(state, L"already exist") || strContainsI(state, L"overwrite") ||
                strContainsI(state, L" replace") || strContainsI(state, L"password") ||
                strContainsI(state, L"Not enough free space available") ||
                strContainsI(state, L"you must choose a new filename") ||
                strContainsI(state, L"Insert disk with") || strContainsI(state, L"[R]etry")) {
                setTrayMessageBoxText(langGet(L"INPUT_NEEDED"));
            }
        }
        if (bPatternSearch && state && *state) patternSearch(state);

        if (!alive) break;
        ULONGLONG now = GetTickCount64();
        if (now - lastSizeTime > 250) {
            lastSizeTime = now;
            __int64 sz = 0;
            dirGetSize(g_app.outdir, &sz);
            __int64 delta = sz - g_app.initdirsize;
            if (delta != lastSize && delta > 0) {
                lastSize = delta;
                WCHAR msg[64];
                _snwprintf(msg, COUNT_OF(msg), L"%.3f MB", (double)delta / (1024.0 * 1024.0));
                setTrayMessageBoxText(msg);
            }
        }
        Sleep(10);
    }

    closeChild(&cp);
    g_app.runPid = 0;

    const WCHAR *outText = sbStr(&cp.out);
    if (outText && *outText && bUseTee) Cout(L"Teelog:\r\n%s", outText);
    if (output) sbAppend(output, outText);
    evaluateLog(outText);
    sbFree(&cp.out);
    return 1;
}

int runInTempOutdirImpl(const WCHAR *tempoutdir, const WCHAR *cmd, const WCHAR *workDir, int showFlag, int bUseCmd, int bUseTee, int bPatternSearch, int bInitialShow) {
    WCHAR tmpFile[PATHBUF], newCmd[PATHBUF * 2];
    pathJoin(tmpFile, PATHBUF, tempoutdir, g_app.filenamefull);
    if (!movePath(g_app.file, tempoutdir, 8, 0)) return 0;

    /* replace occurrences of current file path with the temporary path */
    StrBuf nb;
    sbInit(&nb);
    const WCHAR *p = cmd;
    size_t flen = wcslen(g_app.file);
    while (*p) {
        const WCHAR *hit = wcsstr(p, g_app.file);
        if (!hit) { sbAppend(&nb, p); break; }
        sbAppendN(&nb, p, (size_t)(hit - p));
        sbAppend(&nb, tmpFile);
        p = hit + flen;
    }
    strCopy(newCmd, COUNT_OF(newCmd), sbStr(&nb));
    sbFree(&nb);

    runProcess(newCmd, workDir, showFlag, bUseCmd, bUseTee, bPatternSearch, bInitialShow, NULL);
    Sleep(1000);
    movePath(tmpFile, g_app.file, 0, 0);
    moveFiles(tempoutdir, g_app.outdir, 0, L"", 1, 1);
    return 1;
}

WCHAR *findArchivePassword(const WCHAR *isProtectedCmd, const WCHAR *testCmd, const WCHAR *protectedText, const WCHAR *protectedText2, int iLine, const WCHAR *testText) {
    WCHAR fullCmd[PATHBUF * 2];
    makeCommand(isProtectedCmd, 1, fullCmd, COUNT_OF(fullCmd));
    WCHAR *ret = fetchStdout(fullCmd, g_app.outdir, SW_HIDE, iLine, 0, 0, 0);
    int isProtected = (protectedText && strContains(ret, protectedText)) ||
                      (protectedText2 && strContains(ret, protectedText2));
    free(ret);
    if (!isProtected) return NULL;

    Cout(L"Archive is password protected");
    setTrayMessageBoxText(langGet(L"SEARCHING_PASSWORD"));
    WCHAR *content = readTextFileW(g_app.sPasswordFile);
    if (!content) {
        WCHAR fallback[PATHBUF];
        pathJoin(fallback, PATHBUF, g_app.exeDir, L"passwords.txt");
        content = readTextFileW(fallback);
        if (!content) return NULL;
    }

    int count = 0;
    WCHAR **lines = NULL;
    {
        WCHAR *copy = _wcsdup(content);
        WCHAR *ctx = NULL;
        WCHAR *tok = wcstok(copy, L"\r\n", &ctx);
        int cap = 16;
        lines = (WCHAR **)calloc(cap, sizeof(WCHAR *));
        while (tok) {
            if (count >= cap) { cap *= 2; lines = (WCHAR **)realloc(lines, cap * sizeof(WCHAR *)); }
            lines[count++] = _wcsdup(tok);
            tok = wcstok(NULL, L"\r\n", &ctx);
        }
        free(copy);
    }
    free(content);
    if (count > 0) Cout(L"Trying %d passwords from password list", count);

    WCHAR testFull[PATHBUF * 2];
    makeCommand(testCmd, 1, testFull, COUNT_OF(testFull));
    WCHAR *found = NULL;
    for (int i = 0; i < count; ++i) {
        WCHAR msg[128];
        _snwprintf(msg, COUNT_OF(msg), L"%s (%d/%d)", langGet(L"TESTING_PASSWORD"), i, count);
        setTrayMessageBoxText(msg);
        StrBuf cmd;
        sbInit(&cmd);
        const WCHAR *p = testFull;
        while (*p) {
            const WCHAR *hit = wcsstr(p, L"%PASSWORD%");
            if (!hit) { sbAppend(&cmd, p); break; }
            sbAppendN(&cmd, p, (size_t)(hit - p));
            sbAppend(&cmd, lines[i]);
            p = hit + 10;
        }
        WCHAR *r = fetchStdout(sbStr(&cmd), g_app.outdir, SW_HIDE, 0, 0, 0, 0);
        sbFree(&cmd);
        if (r && strContains(r, testText ? testText : L"All OK")) {
            Cout(L"Password found");
            found = _wcsdup(lines[i]);
            free(r);
            break;
        }
        free(r);
    }
    for (int i = 0; i < count; ++i) free(lines[i]);
    free(lines);
    setTrayMessageBoxText(L"");
    return found;
}

void killHelper(void) {
    if (!g_app.runPid) return;
    Cout(L"Killing helper process %lu", g_app.runPid);
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, g_app.runPid);
    if (h) {
        TerminateProcess(h, 1);
        CloseHandle(h);
    }
    g_app.runPid = 0;
}




