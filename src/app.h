/*
 * Universal Extractor 2 - C / WinAPI port
 * Global application state and cross-module declarations.
 */
#ifndef UNIEXT_APP_H
#define UNIEXT_APP_H

#include "common.h"
#include <commdlg.h>

#define APP_NAME      L"Universal Extractor"
#define APP_VERSION   L"2.1.0"
#define APP_VERSIONID L"2.1"
#define APP_CODENAME  L"in memoriam"
#define APP_TITLE     APP_NAME L" " APP_VERSION

#define URL_WEBSITE_ORIGINAL L"https://www.legroom.net/software/uniextract"
#define URL_WEBSITE          L"https://github.com/dodorz/UniExtract2"
#define URL_GITHUB           L"https://github.com/dodorz/UniExtract2"
#define URL_UPDATE_STABLE    L"https://dodorz.github.io/UniExtract2/data/"
#define URL_UPDATE_NIGHTLY   L"https://dodorz.github.io/UniExtract2/nightly/"
#define URL_GETURL           L"https://dodorz.github.io/UniExtract2/geturl/"

/* Option enums (same order as AutoIt) */
enum { OPTION_KEEP = 0, OPTION_DELETE, OPTION_ASK, OPTION_MOVE };
enum { PROMPT_ASK = 0, PROMPT_ALWAYS, PROMPT_NEVER };
enum { RESULT_UNKNOWN = 0, RESULT_SUCCESS, RESULT_FAILED, RESULT_CANCELED, RESULT_NOFREESPACE };
enum { UNICODE_NONE = 0, UNICODE_MOVE, UNICODE_COPY };
enum { UPDATE_ALL = 0, UPDATE_HELPER, UPDATE_MAIN };
enum { UPDATEMSG_PROMPT = 0, UPDATEMSG_SILENT, UPDATEMSG_FOUND_ONLY };

/* Status strings */
#define USTATUS_SYNTAX        L"syntax"
#define USTATUS_FILEINFO      L"fileinfo"
#define USTATUS_UNKNOWNEXE    L"unknownexe"
#define USTATUS_UNKNOWNEXT    L"unknownext"
#define USTATUS_INVALIDFILE   L"invalidfile"
#define USTATUS_INVALIDDIR    L"invaliddir"
#define USTATUS_NOTPACKED     L"notpacked"
#define USTATUS_BATCH         L"batch"
#define USTATUS_NOTSUPPORTED  L"notsupported"
#define USTATUS_MISSINGEXE    L"missingexe"
#define USTATUS_TIMEOUT       L"timeout"
#define USTATUS_PASSWORD      L"password"
#define USTATUS_MISSINGDEF    L"missingdef"
#define USTATUS_MOVEFAILED    L"movefailed"
#define USTATUS_NOFREESPACE   L"nofreespace"
#define USTATUS_MISSINGPART   L"missingpart"
#define USTATUS_FAILED        L"failed"
#define USTATUS_SUCCESS       L"success"
#define USTATUS_SILENT        L"silent"
#define USTATUS_TRAYEXIT      L"trayexit"

/* Extraction type identifiers */
#define TYPE_7Z           L"7z"
#define TYPE_ACE          L"ace"
#define TYPE_ACTUAL       L"actual"
#define TYPE_AI           L"ai"
#define TYPE_ALZ          L"alz"
#define TYPE_ARC_CONV     L"arc_conv"
#define TYPE_AUDIO        L"audio"
#define TYPE_BCM          L"bcm"
#define TYPE_BOOTIMG      L"bootimg"
#define TYPE_CAB          L"cab"
#define TYPE_CHD          L"chd"
#define TYPE_CHM          L"chm"
#define TYPE_CI           L"ci"
#define TYPE_CIC          L"cic"
#define TYPE_CTAR         L"ctar"
#define TYPE_DGCA         L"dgca"
#define TYPE_DAA          L"daa"
#define TYPE_DCP          L"dcp"
#define TYPE_EI           L"ei"
#define TYPE_ENIGMA       L"enigma"
#define TYPE_FEAD         L"fead"
#define TYPE_FORGE        L"installforge"
#define TYPE_FREEARC      L"freearc"
#define TYPE_FSB          L"fsb"
#define TYPE_GARBRO       L"garbro"
#define TYPE_GHOST        L"ghost"
#define TYPE_HLP          L"hlp"
#define TYPE_INNO         L"inno"
#define TYPE_ISCAB        L"iscab"
#define TYPE_ISCRIPT      L"installscript"
#define TYPE_ISEXE        L"isexe"
#define TYPE_ISZ          L"isz"
#define TYPE_KGB          L"kgb"
#define TYPE_LZ           L"lz"
#define TYPE_LZO          L"lzo"
#define TYPE_LZX          L"lzx"
#define TYPE_MOLE         L"mole"
#define TYPE_MSCF         L"mscf"
#define TYPE_MSI          L"msi"
#define TYPE_MSM          L"msm"
#define TYPE_MSP          L"msp"
#define TYPE_MSU          L"msu"
#define TYPE_NBH          L"nbh"
#define TYPE_NSIS         L"NSIS"
#define TYPE_PDF          L"PDF"
#define TYPE_PEA          L"pea"
#define TYPE_QBMS         L"qbms"
#define TYPE_RAI          L"rai"
#define TYPE_RAR          L"rar"
#define TYPE_RGSS         L"rgss"
#define TYPE_ROBO         L"robo"
#define TYPE_RPA          L"rpa"
#define TYPE_SFARK        L"sfark"
#define TYPE_SIS          L"sis"
#define TYPE_SQLITE       L"sqlite"
#define TYPE_SUPERDAT     L"superdat"
#define TYPE_SWF          L"swf"
#define TYPE_SWFEXE       L"swfexe"
#define TYPE_THINSTALL    L"thinstall"
#define TYPE_TTARCH       L"ttarch"
#define TYPE_UHA          L"uha"
#define TYPE_UIF          L"uif"
#define TYPE_UNITYPACKAGE L"unitypackage"
#define TYPE_UNREAL       L"unreal"
#define TYPE_VIDEO        L"video"
#define TYPE_VIDEO_CONVERT L"videoconv"
#define TYPE_VISIONAIRE3  L"visionaire3"
#define TYPE_VSSFX        L"vssfx"
#define TYPE_VSSFX_PATH   L"vssfxpath"
#define TYPE_WISE         L"wise"
#define TYPE_WIX          L"wix"
#define TYPE_WOLF         L"wolf"
#define TYPE_ZIP          L"zip"
#define TYPE_ZOO          L"zoo"
#define TYPE_ZPAQ         L"zpaq"

#define PACKER_UPX    L"UPX"
#define PACKER_ASPACK L"Aspack"

#define HISTORY_FILE L"File History"
#define HISTORY_DIR  L"Directory History"

/* File type scan entry */
typedef struct {
    WCHAR *scanner;
    WCHAR *type;
} FileTypeEntry;

/* Core application state */
typedef struct App {
    /* installation paths */
    WCHAR exeDir[PATHBUF];
    WCHAR bindir[PATHBUF];
    WCHAR archdir[PATHBUF];
    WCHAR langdir[PATHBUF];
    WCHAR defdir[PATHBUF];
    WCHAR docsdir[PATHBUF];
    WCHAR iconsdir[PATHBUF];
    WCHAR licensedir[PATHBUF];
    WCHAR sUpdater[PATHBUF];
    WCHAR sUpdaterNoAdmin[PATHBUF];
    WCHAR sEnglishLangFile[PATHBUF];
    WCHAR sLogoFile[PATHBUF];
    WCHAR sUniExtract[PATHBUF];
    WCHAR cmdPrefix[PATHBUF];

    /* settings / preference paths */
    WCHAR settingsdir[PATHBUF];
    WCHAR prefs[PATHBUF];
    WCHAR batchQueue[PATHBUF];
    WCHAR logdir[PATHBUF];
    WCHAR userDefDir[PATHBUF];
    WCHAR aDefDirs[2][PATHBUF];
    int   aDefDirCount;
    WCHAR fileScanLogFile[PATHBUF];
    WCHAR sPasswordFile[PATHBUF];

    /* preferences */
    int batchEnabled;
    WCHAR language[64];
    int history;
    int appendext;
    int bOptWarnExecute;
    int bOptCheckFreeSpace;
    int bOptNoTrayIcon;
    int bOptNoStatusBox;
    int bOptHideStatusBoxIfFullscreen;
    int bOptOpenOutDir;
    int eOptDeleteSourceFile;
    int Timeout;                 /* milliseconds */
    int iOptUpdateInterval;
    WCHAR lastupdate[32];
    int addassocenabled;
    int addassocallusers;
    WCHAR addassoc[512];
    WCHAR sOptGuid[128];
    int bOptCreateLog;
    int bOptNightlyUpdates;
    int iCleanup;
    int bOptLockOutputDirectory;
    int bOptKeepOpen;
    int silentmode;
    int extract;
    int checkUnicode;
    int bOptExtractVideo;
    int bOptRememberGuiSizePosition;
    int iTopmost;
    int iOptGuiPosX, iOptGuiPosY, iOptGuiWidth, iOptGuiHeight;
    int eCustomPromptSetting;
    WCHAR sUpdateURL[512];

    /* runtime state */
    WCHAR file[PATHBUF];
    WCHAR filename[PATHBUF];
    WCHAR filenamefull[PATHBUF];
    WCHAR filedir[PATHBUF];
    WCHAR fileext[64];
    WCHAR initoutdir[PATHBUF];
    WCHAR outdir[PATHBUF];
    WCHAR sFileSize[64];
    __int64 initdirsize;
    FILETIME dirmtime;
    int hasDirmtime;

    int prompt;               /* show GUI when no file given */
    int extractMode;
    int iUnicodeMode;
    WCHAR sUnicodeName[PATHBUF];
    WCHAR oldpath[PATHBUF];
    WCHAR oldoutdir[PATHBUF];
    WCHAR oldpathFile[PATHBUF];
    int createdir;
    int reg64;
    int iOsArch;

    int success;
    WCHAR sArcTypeOverride[128];
    WCHAR sMethodSelectOverride[32];

    int exefailed, tridfailed, innofailed, arjfailed, z7failed, zipfailed, iefailed,
        isofailed, gamefailed, observerfailed, unpackfailed, ttarchfailed;
    int isexe;

    /* file scan results */
    FileTypeEntry *filetype;
    int filetypeCount;
    int filetypeCap;

    /* warnings */
    WCHAR **warnings;
    int warningCount;
    int warningCap;

    /* misc runtime */
    HANDLE hMutex;
    HANDLE hTridDll;
    DWORD runPid;
    HWND runTitle;
    WCHAR runTitleText[256];
    int guiMainOpen;
    int guiBatchMode;
    int guiStartExtract;

    /* batch queue */
    WCHAR **queue;
    int queueCount;
} App;

extern App g_app;
extern int g_argc;
extern WCHAR **g_argv;
extern WCHAR g_cmdRaw[PATHBUF * 2];

/* ---- module functions ---- */

/* lang.c */
const WCHAR *langTranslate(const WCHAR *key, const WCHAR *def);
const WCHAR *langTranslateFmt(const WCHAR *key, const WCHAR *def, int nargs, ...);
const WCHAR *langGet(const WCHAR *key);
const WCHAR *langGet1(const WCHAR *key, const WCHAR *a1);
const WCHAR *langGet2(const WCHAR *key, const WCHAR *a1, const WCHAR *a2);
const WCHAR *langGet3(const WCHAR *key, const WCHAR *a1, const WCHAR *a2, const WCHAR *a3);
const WCHAR *langGet4(const WCHAR *key, const WCHAR *a1, const WCHAR *a2, const WCHAR *a3, const WCHAR *a4);
int  hasTranslation(const WCHAR *language);
void getLanguageList(WCHAR ***list, int *count);

/* log.c */
void logInit(void);
void Cout(const WCHAR *fmt, ...);
const WCHAR *logGetFull(void);
void saveLog(const WCHAR *status, WCHAR *outPath, size_t cap);
void addWarning(const WCHAR *msg);
int  warningCount(void);
const WCHAR *warningGet(int i);
const WCHAR *getDateTimeStr(void);

/* prefs.c */
void initPaths(void);
void readPrefs(void);
void writePrefs(void);
void savePref(const WCHAR *name, const WCHAR *value);
void savePrefInt(const WCHAR *name, int value);
int  loadPrefInt(const WCHAR *name, int *value, int minVal);
int  loadPrefStr(const WCHAR *name, WCHAR *value, size_t cap);
void readHist(const WCHAR *section, StrBuf *out);
void writeHist(const WCHAR *section, const WCHAR *newVal);
int  getLastOutdir(WCHAR *out, size_t cap);

/* process.c */
int  makeCommand(const WCHAR *f, int bUseCmd, WCHAR *out, size_t cap);
WCHAR *fetchStdout(const WCHAR *cmd, const WCHAR *workDir, int showFlag, int iLine, int bOutput, int bUseCmd, int bMakeCommand);
int  runProcess(const WCHAR *cmd, const WCHAR *workDir, int showFlag, int bUseCmd, int bUseTee, int bPatternSearch, int bInitialShow, StrBuf *output);
int  runInTempOutdirImpl(const WCHAR *tempoutdir, const WCHAR *cmd, const WCHAR *workDir, int showFlag, int bUseCmd, int bUseTee, int bPatternSearch, int bInitialShow);
#define RITO_SEL(_1,_2,_3,_4,_5,_6,_7,_8,NAME,...) NAME
#define rito8(a,b,c,d,e,f,g,h) runInTempOutdirImpl(a,b,c,d,e,f,g,h)
#define rito7(a,b,c,d,e,f,g) runInTempOutdirImpl(a,b,c,d,e,f,g,1)
#define runInTempOutdir(...) RITO_SEL(__VA_ARGS__, rito8, rito7)(__VA_ARGS__)
WCHAR *findArchivePassword(const WCHAR *isProtectedCmd, const WCHAR *testCmd, const WCHAR *protectedText, const WCHAR *protectedText2, int iLine, const WCHAR *testText);
int  patternSearch(const WCHAR *s);
void killHelper(void);

/* scan.c */
void filetypeAdd(const WCHAR *scanner, const WCHAR *type);
const WCHAR *filetypeGet(int bHeader, int width, StrBuf *out);
void fileScanTrid(int analyze);
void fileScanUnixFile(void);
void fileScanMediaInfo(void);
void fileScanExeInfo(int bUseCmd);
void fileScanPeid(const WCHAR *sType, int analyze);
void fileCompare(const WCHAR *sFileType);
void tridCompare(const WCHAR *sFileType);
void userDefCompare(const WCHAR *sFileType, const WCHAR *section);
void initialCheckExt(void);
void isExe(void);
int  tridLibLoad(void);
int  tridLibAnalyse(const WCHAR *sFile);
const WCHAR *tridLibGetType(int index);
const WCHAR *tridLibGetExtension(int index);
void tridLibClose(void);
int  tridLibAnalyseSimple(const WCHAR *sFile, StrBuf *out);
int  renameWithTridExtension(const WCHAR *path, int bAnalyse);

/* extract.c */
void startExtraction(void);
int  extractImpl(const WCHAR *arctype, const WCHAR *arcdisp, const WCHAR *additionalParams, int returnSuccess, int returnFail);
#define DISP_NONE ((const WCHAR *)(INT_PTR)-1)
#define EX_SEL(_1,_2,_3,_4,_5,NAME,...) NAME
#define extract5(a,b,c,d,e) extractImpl(a,b,c,d,e)
#define extract4(a,b,c,d) extractImpl(a,b,c,d,0)
#define extract3(a,b,c) extractImpl(a,b,c,0,0)
#define extract2(a,b) extractImpl(a,b,NULL,0,0)
#define extract(...) EX_SEL(__VA_ARGS__, extract5, extract4, extract3, extract2)(__VA_ARGS__)
int  extractDiskImageImpl(const WCHAR *arctype, const WCHAR *arcdisp, const WCHAR *additionalParams);
#define DISP_SEL(_1,_2,_3,NAME,...) NAME
#define disp3(a,b,c) extractDiskImageImpl(a,b,c)
#define disp2(a,b) extractDiskImageImpl(a,b,NULL)
#define extractDiskImage(...) DISP_SEL(__VA_ARGS__, disp3, disp2)(__VA_ARGS__)
void pluginExtract(const WCHAR *sPlugin, const WCHAR *tempoutdir);
void replacePlaceholders(const WCHAR *in, int bQuote, StrBuf *out);
int  check7z(const WCHAR *arcdisp, int bIsDiskImage, int returnSuccess, int returnFail);
int  checkAlz(void);
int  checkArj(void);
void checkBin(void);
int  checkGame(int bUseGaup, int bUseGarbro);
int  checkGarbro(const WCHAR *arcdisp);
int  checkIE(void);
int  checkInno(void);
int  checkInstallShieldCab(void);
int  checkIso(int returnSuccess, int returnFail);
int  checkLessmsi(void);
int  checkNSIS(void);
int  checkTotalObserver(const WCHAR *arcdisp);
void checkExt(void);
void moveInputFileIfNecessary(void);
void unpackPacker(const WCHAR *packer);
void cleanupFiles(const WCHAR *const *files, int count, int mode, const WCHAR *destination);
void bmsExtract(const WCHAR *name);

/* helpers.c */
void filenameParse(const WCHAR *f);
void validateOutputDirectory(void);
void createOutdir(void);
const WCHAR *getFileName(void);
void moveFiles(const WCHAR *source, const WCHAR *dest, int force, const WCHAR *omit, int removeSourceDir, int bShowStatus);
int  movePath(const WCHAR *src, const WCHAR *dst, int flags, int bIsFolder);
int  fileSearchFirst(const WCHAR *path, const WCHAR *mask, WCHAR *out, size_t cap);
int  fileSearchFirstMultiExt(const WCHAR *path, const WCHAR *mask, const WCHAR *exts, WCHAR *out, size_t cap);
void returnFiles(const WCHAR *dir, StrBuf *out);
void createRenamedCopy(const WCHAR *ext);
void appendExtensions(const WCHAR *path);
void renameBase64PathNames(const WCHAR *path);
void tempDirName(const WCHAR *dir, int len, WCHAR *out, size_t cap);
int  hasPlugin(const WCHAR *plugin, int returnFail);
int  hasFFMPEG(void);
int  hasNetFramework(const WCHAR *version, int bTerminate);
int  hasFreeSpace(const WCHAR *path, double modifier);
void warnExecute(const WCHAR *command, StrBuf *out);
void showTrayMessageBox(const WCHAR *message);
void setTrayMessageBoxText(const WCHAR *text);
void deleteTrayMessageBox(void);
int  promptBox(UINT flags, const WCHAR *msgKey, int nargs, ...);
void evaluateLog(const WCHAR *log);
void parseWarnings(const WCHAR *log);

/* gui.c */
int  createMainGui(void);
void guiShowFileScan(void);
void guiShowUnknownExt(void);
void guiShowErrorWithFeedback(const WCHAR *titleKey, const WCHAR *text);
void guiShowCommandLineHelp(void);
void guiShowAbout(void);
int  guiMethodSelect(const WCHAR *title, const WCHAR *const *options, int count, const WCHAR *arcdisp);
const WCHAR *guiMethodSelectList(const WCHAR *title, const WCHAR *const *entries, int count, const WCHAR *standard, const WCHAR *textKey);
void guiPrefs(void);
void guiBatchShow(void);
void guiBatchClear(void);
void guiBatchAddDirectory(const WCHAR *dir);
void guiFirstStart(void);
void guiPlugins(HWND parent, const WCHAR *selection);
void guiUninstall(void);
void guiContextMenu(void);
int  guiWarnExecute(void);
void guiMessage(UINT flags, const WCHAR *title, const WCHAR *text);
void guiSavePosition(void);
void guiCreateTray(void);
void guiDestroyTray(void);
void guiUpdateTrayTooltip(const WCHAR *text);

/* batch.c */
void addToBatch(void);
int  getBatchQueue(void);
void saveBatchQueue(void);
void batchQueuePop(void);
void enableBatchMode(int enable);
void getCmd(StrBuf *out, int silent);

/* main.c */
void terminateApp(const WCHAR *status, const WCHAR *fname, const WCHAR *arctype, const WCHAR *arcdisp);

/* update.c */
void checkUpdate(int silentMode, int checkInterval, int mode, int showProgress);
void afterUpdate(void);

#endif /* UNIEXT_APP_H */


