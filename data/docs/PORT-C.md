# C / WinAPI 移植说明（port/c-winapi 分支）

本分支将 UniExtract2 的主程序从 AutoIt 移植到 **C + Win32 API（纯 WinAPI，无第三方 GUI 库）**，
保持原有的命令行接口、配置文件位置、语言文件格式和 `def/*.ini` 提取器定义格式不变，
以便继续复用现有的 `bin/` 辅助工具和 `lang/`、`def/`、`English.ini`。

## 构建

需要 Visual Studio Build Tools（MSVC `cl.exe` / `rc.exe`）。

```powershell
# 默认构建 x86（与 AutoIt 原版一致：32 位进程 + WOW64，可使用 bin 下的 32 位 DLL）
powershell -ExecutionPolicy Bypass -File .\build.ps1

# 也可以显式指定架构
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Arch x86 -Clean
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Arch x64 -Clean
```

输出：`build\<arch>\UniExtract.exe`。支持 `x86`（默认）、`x64`、`arm64` 三个目标架构；
`arm64` 需要安装 MSVC ARM64 生成工具（`Microsoft.VisualStudio.Component.VC.Tools.ARM64`）。

## GitHub CI

- `.github/workflows/build-platform.yml`：可复用的单平台工作流（`workflow_call`）。
  针对输入的一个架构分别执行：构建 → 恢复/缓存辅助工具 `bin/` →（x86 时）运行提取测试 →
  调用 `tools/package-portable.ps1` 生成该架构的便携包 → 上传两个产物：
  `UniExtract-<arch>-exe`（原始 exe）与 `UniExtract-<arch>-portable`（`UniExtract-<arch>.zip` 便携包）。
- `.github/workflows/build.yml`：在 `master` 推送 / PR / 手动触发时以矩阵方式分别调用
  `build-platform.yml` 构建并打包 `x86`、`x64`、`arm64`，每个平台独立任务、独立产物。
- `.github/workflows/stable-release.yml`：版本 tag 触发，先校验 `src/app.h` 中的
  `APP_VERSION`，再以三个独立任务分别构建打包 x86/x64/arm64；`release` 任务汇总产物，
  在 Release 中附加 `UniExtract-x86.zip`、`UniExtract-x64.zip`、`UniExtract-arm64.zip`
  及对应的 `UniExtract-<arch>.exe`，同时用 x86 构建部署 `data/` 更新站点。
- `.github/workflows/nightly-update.yml`：三个独立任务分别构建打包三平台，`deploy` 任务用
  x86 构建部署 `nightly/` 更新站点；各平台产物同样上传为独立 artifact。
- `tools/package-portable.ps1`：将 `UniExtract.exe`、`bin/`、`def/`、`lang/`、`English.ini`、
  `docs/`、`support/` 及更新器打包为 `dist/UniExtract-<arch>.zip`。
- `tools/ensure-arm64-toolchain.ps1`：检查 runner 是否具备 ARM64 MSVC 工具链，缺失时
  自动调用 Visual Studio Installer 安装该组件。

> 更新站点始终使用 **x86** 主程序（与 32 位 `bin\` 辅助 DLL 匹配）；
> `x64` 与 `arm64` 便携包可正常启动和调用 `bin\x64\` 外部工具，但无法加载 32 位的
> TrIDLib.dll / MediaInfo.dll。辅助工具从上游基线恢复到临时目录后仅拷贝 `bin/` 与更新器，
> 不会覆盖仓库中的 `def/`、`lang/`、`English.ini`。

> 注意：`bin\MediaInfo.dll`、`bin\TrIDLib.dll`、`bin\file\bin\file.exe` 均为 32 位二进制，
> 因此默认构建为 **x86**。x64 版本可以编译和运行，但上述 32 位 DLL 无法加载。
> 主程序仍会按原版逻辑在 64 位系统上使用 `bin\x64\` 下的 7z / UnRAR / ffmpeg 等外部程序。

## 代码结构

| 文件 | 对应 AutoIt 部分 | 说明 |
| --- | --- | --- |
| `src/common.h` | 常量 / 工具声明 | 宽字符字符串、路径、INI、注册表、文件工具声明 |
| `src/app.h` | 全局变量 / 常量 | 全局状态 `App g_app`、状态码、提取类型、各模块接口 |
| `src/util.c` | 零散工具函数 | StrBuf、路径、INI、注册表、文件/目录、Base64、环境变量展开等 |
| `src/lang.c` | `t()` / `GetLanguageList()` | 读取 `lang\<lang>.ini` 与 `English.ini`，`%name/%n/%t/%1..` 替换 |
| `src/log.c` | `Cout()` / `SaveLog()` / `AddWarning()` | 内存日志 + UTF-16 日志文件；设置 `UE_DEBUG=1` 可同时写 `%TEMP%\ue_debug.log` |
| `src/prefs.c` | `ReadPrefs()` / `WritePrefs()` / 历史记录 | 设置目录选择逻辑（可写则用程序目录，否则 `%APPDATA%\Bioruebe\UniExtract`） |
| `src/process.c` | `_Run()` / `FetchStdout()` / `_MakeCommand()` / `_FindArchivePassword()` | CreateProcess + 管道捕获输出、超时、进度解析、密码列表尝试 |
| `src/scan.c` | `FileScan_*` / `filecompare()` / `tridcompare()` / `UserDefCompare()` | TrID（TrIDLib.dll）、file(1)、Exeinfo PE、PEiD、MediaInfo 扫描 |
| `src/extract.c` | `StartExtraction()` / `IsExe()` / `extract()` / `Check*()` / `pluginExtract()` | 提取主流程与各类型分支、定义文件插件、`unpack()`、`Cleanup()`、BMS 脚本 |
| `src/helpers.c` | `FilenameParse()` / `MoveFiles()` / `HasPlugin()` 等 | 路径解析、输出目录、移动/清理、空闲空间、.NET 检测、提示框、日志判定 |
| `src/batch.c` | `AddToBatch()` / `BatchQueuePop()` 等 | UTF-16 批处理队列文件读写与链式执行 |
| `src/gui.c` | `CreateGUI()` / 各类对话框 / 托盘 | 纯 Win32 控件实现的主窗口、扫描结果、错误提示、方法选择、首选项、批处理等 |
| `src/update.c` | `CheckUpdate()` | 基于 WinHTTP 读取更新 `index`，比较本地文件大小/MD5（简化实现） |
| `src/main.c` | 入口流程 / `ParseCommandLine()` / `terminate()` | 启动、命令行解析、互斥体、退出码与提示逻辑 |
| `src/UniExtract.rc` | AutoIt3Wrapper 资源指令 | 图标与版本信息 |

## 已实现的功能

- 命令行：`/help`、`/scan`、`/silent`、`/nolog`、`/batch`、`/batchclear`、`/sub`、`/last`、
  `/type=<extractor>[数字]`、`/close`、`/update`、`/updatehelper(s)`、`/plugins`、`/uninstall`、
  `/afterupdate`、`/removeuserdata`。
- 设置与历史：`UniExtract.ini` 读写（UTF-16）、File/Directory History、语言自动回退。
- 文件扫描：TrID（TrIDLib.dll）、Unix File Tool（`bin\file\bin\file.exe`，兼容旧路径）、
  Exeinfo PE 命令行日志模式、PEiD（窗口自动化）、MediaInfo（仅扫描模式）、
  `def\registry.ini` 用户定义匹配、扩展名回退、`InitialCheckExt()` 特殊扩展名。
- 提取：`extract()` 中全部内置类型分支均已移植到 C（部分依赖 GUI 自动化的冷门类型做了简化，
  见下文“已知差异”），支持 `def\*.ini` 定义文件插件、`Cleanup()`、`MoveFiles()`、
  Unicode 路径自动移动/复制、磁盘映像二次提取、密码列表（`passwords.txt`）、
  打包器脱壳（UPX / Aspack）、BMS 脚本（通过 `sqlite3.exe` 查询 `BMS.db`）。
- 日志与结果判定：`EvaluateLog()`、`ParseWarnings()`、`SaveLog()`、批处理 `errorlog.txt`、
  `filescan.txt`（静默扫描）。
- 退出码：与 AutoIt 版一致的 1、3–14、99。
- GUI：主窗口（文件/目标目录、提取/仅扫描、静默、保持打开、置顶、锁定输出目录、菜单、拖放）、
  首选项、扫描结果/未知类型/不支持提示、提取方法选择（单选与列表）、批处理查看/清空、
  警告执行确认、命令行帮助、关于、托盘图标与状态浮窗。

## 已知差异 / 后续工作

1. **依赖 GUI 自动化的提取器**：`exeinfo` 的 Rip 功能（MSCF/SWF EXE/Wise MSI）、
   `Ghost Installer`、`Thinstall`、`InstallShield isxunpack / /b`、`Wise` 的 WUN / `/x` 分支、
   `SWF` 逐对象提取、`ArcConv`、`U3/PEA` 交互窗口、`Visionaire3` 文件名生成、`TTARCH` 游戏选择、
   `Video` 多轨道拆分、`MSCF`、`UNITYPACKAGE` 重命名等仅做了基础/简化处理或保留为 TODO。
   这些分支在源码中有清晰注释，可按原 AutoIt 逻辑逐步补全。
2. **更新器**：`checkUpdate()` 目前只做索引比对并提示/打开 Release 页面，
   尚未实现自动下载与文件替换（`UniExtractUpdater*.exe` 仍随项目提供）。
3. **插件管理器 / 首次启动向导 / 卸载 / 右键菜单安装**：已提供基础对话框或占位实现，
   未完整移植原版所有页面与下载逻辑。
4. **媒体/视频多流提取**：目前简化为提取第一条音轨/转码，未逐流拆分。
5. **GUI 细节**：未使用 Koda 布局与 GDI+ PNG 徽标；主窗口/对话框已按系统 DPI 缩放（manifest 声明 PerMonitorV2，ClearType 字体），但未做深色主题适配。
6. **x64 构建**：可编译，但受 32 位 DLL（TrIDLib、MediaInfo、file）限制，推荐 x86。

## 自动化测试

`tests/run-tests.ps1` 是端到端回归测试：用 `bin/` 中的工具和内置合成器生成样本文件，
以 `/silent` 模式调用 `UniExtract.exe` 并校验退出码与解包结果。

```powershell
# 需先有 bin/（./tools/update-helpers.ps1 -Base -Upgrade）并完成构建
powershell -ExecutionPolicy Bypass -File .\tests\run-tests.ps1 -Exe .\build\x86\UniExtract.exe

# 只跑部分用例 / 保留工作目录排查
powershell -ExecutionPolicy Bypass -File .\tests\run-tests.ps1 -Filter 'tar*' -KeepWork
```

当前覆盖（46 个用例）：

- 自动生成样本：7z、zip、tar、tar.gz、tar.bz2、tar.xz、gzip、bzip2、xz、wim、cab、iso、
  binhex (.hqx)、asar、FreeArc (.arc，含自动检测与 `/type=arc` 定义插件)、zpaq、lzip (.lz)、lzop (.lzo)、
  ARJ、UHARC (.uha)
- 公开样本文件（`tests/samples/`，来源与许可见其 README）：RAR、LHA/LZH、CPIO、Unix ar、RPM、tar.Z、
  ACE、ZOO、CHM、StuffIt (.sit)、MSI、MSP、NSIS 安装包
- 其他格式：pdf、sqlite (.sql 导出)、mo（GNU gettext 定义插件）、qm（Qt 翻译定义插件）、uu（uuencode 定义插件）
- 行为/命令行：`/scan` 扫描日志、`/type=7z` 覆盖、单文件参数默认输出目录、`/help /silent`、
  无效文件退出码 5、批处理入队/清空、加密 zip 通过 `passwords.txt` 自动尝试密码

测试通过环境变量 `UNIEXTRACT_SETTINGS_DIR` 隔离设置目录，不会影响用户真实配置。

CI 中测试会在每次构建（`build.yml`）、发布（`stable-release.yml`）和每日更新（`nightly-update.yml`）
时自动执行（针对 x86 主程序；x64/arm64 因无法加载 32 位辅助 DLL 不在测试矩阵内）。

仍未被覆盖的格式（Inno Setup、InstallShield CAB、ALZ、BMS 游戏归档、RPA/RGSS/TTARCH/FSB 等）
详见 `tests/samples/README.md`，可后续补充小型固定样本文件。

## 调试

设置环境变量 `UE_DEBUG=1` 后运行，日志会额外写入 `%TEMP%\ue_debug.log`（UTF-16LE）。
