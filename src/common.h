/*
 * Universal Extractor 2 - C / WinAPI port
 * Common includes and helpers.
 */
#ifndef UNIEXT_COMMON_H
#define UNIEXT_COMMON_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <objbase.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#define PATHBUF 4096
#define SMALLBUF 512
#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

/* ---------------------------------------------------------------- */
/* Dynamic string buffer                                            */
/* ---------------------------------------------------------------- */
typedef struct {
    WCHAR *buf;
    size_t len;
    size_t cap;
} StrBuf;

void sbInit(StrBuf *sb);
void sbFree(StrBuf *sb);
void sbClear(StrBuf *sb);
void sbReserve(StrBuf *sb, size_t extra);
void sbAppend(StrBuf *sb, const WCHAR *s);
void sbAppendN(StrBuf *sb, const WCHAR *s, size_t n);
void sbAppendChar(StrBuf *sb, WCHAR c);
void sbAppendFmt(StrBuf *sb, const WCHAR *fmt, ...);
const WCHAR *sbStr(StrBuf *sb);
WCHAR *sbDetach(StrBuf *sb);

/* ---------------------------------------------------------------- */
/* Utility helpers (util.c)                                         */
/* ---------------------------------------------------------------- */
int  strEqI(const WCHAR *a, const WCHAR *b);
int  strStartsWithI(const WCHAR *s, const WCHAR *prefix);
int  strStartsWith(const WCHAR *s, const WCHAR *prefix);
int  strContainsI(const WCHAR *s, const WCHAR *needle);
int  strContains(const WCHAR *s, const WCHAR *needle);
const WCHAR *strLastChar(const WCHAR *s, WCHAR c);
void strCopy(WCHAR *dst, size_t cap, const WCHAR *src);
void strCat(WCHAR *dst, size_t cap, const WCHAR *src);
void strTrimRight(WCHAR *s);
void strTrimLeft(WCHAR *s);
void strTrim(WCHAR *s);
int  strToIntDef(const WCHAR *s, int def);

/* Path helpers */
void pathDirName(const WCHAR *path, WCHAR *out, size_t cap);
const WCHAR *pathFileName(const WCHAR *path);
void pathJoin(WCHAR *out, size_t cap, const WCHAR *a, const WCHAR *b);
void pathAppendSep(WCHAR *path, size_t cap);
void pathRemoveTrailingSep(WCHAR *path);
void pathFull(const WCHAR *path, WCHAR *out, size_t cap);
void pathCombine(WCHAR *out, size_t cap, const WCHAR *dir, const WCHAR *name);
int  pathIsDirectory(const WCHAR *path);
int  pathExists(const WCHAR *path);
int  pathIsRelative(const WCHAR *path);
int  pathIsUNC(const WCHAR *path);
void pathTempFile(const WCHAR *dir, const WCHAR *prefix, const WCHAR *ext, WCHAR *out, size_t cap);
int  ensureDir(const WCHAR *path);
int  ensureParentDir(const WCHAR *path);

/* INI helpers (wide, unicode aware) */
void iniRead(const WCHAR *file, const WCHAR *section, const WCHAR *key, const WCHAR *def, WCHAR *out, size_t cap);
int  iniReadInt(const WCHAR *file, const WCHAR *section, const WCHAR *key, int def);
int  iniWrite(const WCHAR *file, const WCHAR *section, const WCHAR *key, const WCHAR *value);
int  iniWriteInt(const WCHAR *file, const WCHAR *section, const WCHAR *key, int value);
int  iniDeleteKey(const WCHAR *file, const WCHAR *section, const WCHAR *key);
int  iniReadSection(const WCHAR *file, const WCHAR *section, WCHAR ***keys, WCHAR ***vals, int *count);
void iniFreeSection(WCHAR **keys, WCHAR **vals, int count);
int  iniDeleteSection(const WCHAR *file, const WCHAR *section);

/* Registry helpers */
int  regReadStr(HKEY root, const WCHAR *subkey, const WCHAR *name, WCHAR *out, size_t cap);
int  regReadDword(HKEY root, const WCHAR *subkey, const WCHAR *name, DWORD *out);
int  regWriteDword(HKEY root, const WCHAR *subkey, const WCHAR *name, DWORD val);
int  regWriteStr(HKEY root, const WCHAR *subkey, const WCHAR *name, const WCHAR *val);
int  regKeyExists(HKEY root, const WCHAR *subkey);
int  regDeleteKeyTree(HKEY root, const WCHAR *subkey);

/* File helpers */
WCHAR *readFileAll(const WCHAR *path, size_t *sizeOut);
WCHAR *readTextFileW(const WCHAR *path);
int  writeFileAll(const WCHAR *path, const WCHAR *data, size_t bytes);
int  fileDeleteRetry(const WCHAR *path, int sleepMs);
int  dirGetSize(const WCHAR *path, __int64 *sizeOut);
int  dirRemoveRecursive(const WCHAR *path);
int  fileMoveEx(const WCHAR *src, const WCHAR *dst, int flags);
int  dirMoveEx(const WCHAR *src, const WCHAR *dst, int flags);
int  fileCopyEx(const WCHAR *src, const WCHAR *dst, int failIfExists);
int  hasWriteAccess(const WCHAR *path, int bDelete);
int  canAccess(const WCHAR *path);
int  driveFreeMB(const WCHAR *path, double *freeMB);
int  getFileTimeWrite(const WCHAR *path, FILETIME *ft);
int  fileGetSizeMB(const WCHAR *path, double *mb);

/* Strings / misc */
void formatDateTime(WCHAR *out, size_t cap, int withMs);
const WCHAR *osLanguageName(void);
int  isWin10OrNewer(void);
int  isWin7OrNewer(void);
int  isWinXP(void);
int  isAdmin(void);
void getAppPath(WCHAR *out, size_t cap);
void envParse(const WCHAR *in, WCHAR *out, size_t cap);
void quoteString(const WCHAR *in, WCHAR *out, size_t cap, int bDouble);
void base64DecodeUtf16(const WCHAR *input, WCHAR *out, size_t cap);
int  wildcardMatch(const WCHAR *pattern, const WCHAR *name);
void randomName(WCHAR *out, int len, int lowerOnly);
unsigned int rngNext(void);
void rngSeed(void);

/* Logging (log.c) */
void logInit(void);
void Cout(const WCHAR *fmt, ...);
const WCHAR *logGetFull(void);
const WCHAR *getDateTimeStr(void);
void saveLog(const WCHAR *status, WCHAR *outPath, size_t cap);
void addWarning(const WCHAR *msg);
int  warningCount(void);
const WCHAR *warningGet(int i);

#endif /* UNIEXT_COMMON_H */

