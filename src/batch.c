/* Universal Extractor 2 - C/WinAPI port: batch queue */
#include "app.h"

void getCmd(StrBuf *out, int silent) {
    sbClear(out);
    if (!g_app.file[0]) return;
    WCHAR q[PATHBUF];
    quoteString(g_app.file, q, PATHBUF, 0);
    sbAppend(out, q);
    if (g_app.extract) {
        if (strEqI(g_app.outdir, L"/sub")) {
            sbAppend(out, L" /sub");
        } else if (g_app.outdir[0]) {
            sbAppend(out, L" \"");
            sbAppend(out, g_app.outdir);
            sbAppend(out, L"\"");
        }
    } else {
        sbAppend(out, L" /scan");
    }
    if (g_app.silentmode || silent) sbAppend(out, L" /silent");
}

void enableBatchMode(int enable) {
    if (enable) {
        fileDeleteRetry(g_app.fileScanLogFile, 0);
        g_app.guiBatchMode = 1;
    } else {
        fileDeleteRetry(g_app.batchQueue, 0);
        g_app.guiBatchMode = 0;
    }
    g_app.batchEnabled = enable ? 1 : 0;
    savePrefInt(L"batchenabled", g_app.batchEnabled);
}

static int isMultipartQueueMatch(const WCHAR *name, const WCHAR *queueContent) {
    WCHAR low[PATHBUF];
    strCopy(low, PATHBUF, name);
    CharLowerW(low);
    const WCHAR *part = wcsstr(low, L".part");
    WCHAR base[PATHBUF] = { 0 };
    if (part) {
        const WCHAR *q = part + 5;
        while (*q && iswdigit(*q)) ++q;
        if (q > part + 5 && strEqI(q, L".rar")) {
            size_t n = (size_t)(part - low);
            memcpy(base, low, n * sizeof(WCHAR));
            base[n] = 0;
            return strContainsI(queueContent, base);
        }
    }
    size_t l = wcslen(low);
    if (l > 4 && iswdigit(low[l - 1]) && iswdigit(low[l - 2]) && iswdigit(low[l - 3])) {
        size_t n = l - 3;
        memcpy(base, low, n * sizeof(WCHAR));
        base[n] = 0;
        return strContainsI(queueContent, base);
    }
    const WCHAR *r = strLastChar(low, L'.');
    if (r && (strEqI(r, L".rar") || (r[1] == L'r' && iswdigit(r[2])))) {
        size_t n = (size_t)(r - low);
        memcpy(base, low, n * sizeof(WCHAR));
        base[n] = 0;
        return strContainsI(queueContent, base);
    }
    return 0;
}

void addToBatch(void) {
    StrBuf cmdLine;
    sbInit(&cmdLine);
    getCmd(&cmdLine, 0);
    if (!g_app.file[0]) {
        Cout(L"Failed to add file to batch queue: invalid file parameter: %s", g_app.file);
        sbFree(&cmdLine);
        return;
    }

    WCHAR *content = readTextFileW(g_app.batchQueue);
    int addFile = 1;
    if (content && strContainsI(content, sbStr(&cmdLine))) {
        addFile = promptBox(MB_ICONQUESTION | MB_YESNO, L"BATCH_DUPLICATE", 1, g_app.filenamefull);
    } else if (isMultipartQueueMatch(g_app.filenamefull, content ? content : L"")) {
        addFile = 0;
    }
    free(content);

    if (!addFile) {
        Cout(L"Not adding duplicate file %s", g_app.filenamefull);
        sbFree(&cmdLine);
        return;
    }

    ensureParentDir(g_app.batchQueue);
    HANDLE h = CreateFileW(g_app.batchQueue, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        Cout(L"Failed to open batch queue");
        sbFree(&cmdLine);
        return;
    }
    LARGE_INTEGER sz;
    GetFileSizeEx(h, &sz);
    DWORD wr;
    if (sz.QuadPart == 0) {
        WORD bom = 0xFEFF;
        WriteFile(h, &bom, 2, &wr, NULL);
    }
    SetFilePointer(h, 0, NULL, FILE_END);
    WCHAR line[PATHBUF * 2];
    _snwprintf(line, COUNT_OF(line), L"%s\r\n", sbStr(&cmdLine));
    WriteFile(h, line, (DWORD)(wcslen(line) * sizeof(WCHAR)), &wr, NULL);
    CloseHandle(h);
    Cout(L"File added to batch queue: %s", sbStr(&cmdLine));
    enableBatchMode(1);
    sbFree(&cmdLine);
}

int getBatchQueue(void) {
    for (int i = 0; i < g_app.queueCount; ++i) free(g_app.queue[i]);
    free(g_app.queue);
    g_app.queue = NULL;
    g_app.queueCount = 0;

    WCHAR *content = readTextFileW(g_app.batchQueue);
    if (!content) return 0;
    int cap = 16;
    g_app.queue = (WCHAR **)calloc(cap, sizeof(WCHAR *));
    WCHAR *ctx = NULL;
    WCHAR *tok = wcstok(content, L"\r\n", &ctx);
    while (tok) {
        if (*tok) {
            if (g_app.queueCount >= cap) { cap *= 2; g_app.queue = (WCHAR **)realloc(g_app.queue, cap * sizeof(WCHAR *)); }
            g_app.queue[g_app.queueCount++] = _wcsdup(tok);
        }
        tok = wcstok(NULL, L"\r\n", &ctx);
    }
    free(content);
    if (g_app.queueCount > 0) {
        enableBatchMode(1);
        return 1;
    }
    return 0;
}

void saveBatchQueue(void) {
    Cout(L"Saving batch queue");
    ensureParentDir(g_app.batchQueue);
    HANDLE h = CreateFileW(g_app.batchQueue, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    WORD bom = 0xFEFF;
    DWORD wr;
    WriteFile(h, &bom, 2, &wr, NULL);
    for (int i = 0; i < g_app.queueCount; ++i) {
        WriteFile(h, g_app.queue[i], (DWORD)(wcslen(g_app.queue[i]) * sizeof(WCHAR)), &wr, NULL);
        if (i + 1 < g_app.queueCount) {
            WCHAR crlf[2] = { L'\r', L'\n' };
            WriteFile(h, crlf, 4, &wr, NULL);
        }
    }
    CloseHandle(h);
}

void batchQueuePop(void) {
    if (g_app.queueCount < 1) getBatchQueue();
    if (g_app.queueCount < 1) {
        Cout(L"Batch queue empty");
        enableBatchMode(0);
        if (pathExists(g_app.fileScanLogFile)) ShellExecuteW(NULL, L"open", g_app.fileScanLogFile, NULL, NULL, SW_SHOW);
        WCHAR errPath[PATHBUF];
        pathJoin(errPath, PATHBUF, g_app.logdir, L"errorlog.txt");
        WCHAR *err = readTextFileW(errPath);
        if (err && *err) {
            WCHAR *msg = (WCHAR *)malloc((wcslen(err) + 256) * sizeof(WCHAR));
            if (msg) {
                _snwprintf(msg, wcslen(err) + 255, L"%s", langGet1(L"BATCH_FINISH", err));
                guiMessage(MB_ICONWARNING, APP_NAME, msg);
                free(msg);
            }
        }
        free(err);
        DeleteFileW(errPath);
        if (g_app.bOptKeepOpen) {
            WCHAR self[PATHBUF];
            getAppPath(self, PATHBUF);
            ShellExecuteW(NULL, L"open", self, NULL, NULL, SW_SHOW);
        }
        return;
    }

    WCHAR *element = g_app.queue[0];
    for (int i = 1; i < g_app.queueCount; ++i) g_app.queue[i - 1] = g_app.queue[i];
    g_app.queueCount--;
    Cout(L"Next batch element: %s", element);
    saveBatchQueue();

    WCHAR self[PATHBUF], args[PATHBUF * 2];
    getAppPath(self, PATHBUF);
    _snwprintf(args, COUNT_OF(args), L"%s", element);
    free(element);
    ShellExecuteW(NULL, L"open", self, args, NULL, SW_SHOW);
}

