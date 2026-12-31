# 测试样本来源与许可

本目录包含无法用 `bin/` 中现有工具自动生成、因而从公开项目获取或自行编译的小型测试样本。
`tests/run-tests.ps1` 会在测试时把这些文件复制/解压到临时工作目录。

| 文件 | 格式 | 来源 | 许可 / 说明 |
| --- | --- | --- | --- |
| `sample.rar` | RAR5 (stored) | [libarchive](https://github.com/libarchive/libarchive) `libarchive/test/test_read_format_rar5_stored.rar.uu`（解码后） | BSD-2-Clause（libarchive 测试套件） |
| `sample.lzh` | LHA (lh0) | libarchive `test_read_format_lha_lh0.lzh.uu` | BSD-2-Clause |
| `sample.cpio` | CPIO | libarchive `test_compat_cpio_1.cpio.uu` | BSD-2-Clause |
| `sample.ar` | Unix ar | libarchive `test_read_format_ar.ar.uu` | BSD-2-Clause |
| `sample.rpm` | RPM | libarchive `test_read_format_cpio_svr4_bzip2_rpm.rpm.uu` | BSD-2-Clause |
| `sample.tar.Z` | compress'd tar | libarchive `test_compat_mac-1.tar.Z.uu` | BSD-2-Clause |
| `sample.ace` | ACE | [droe/acefile-testdata](https://github.com/droe/acefile-testdata) `codepage/ace32-cafe-...ace` | 仓库 README：测试数据为各类宽松许可，无专有/机密内容 |
| `sample.zoo` | ZOO | [troglobit/zoo](https://github.com/troglobit/zoo) `sample.zoo` | Public Domain / Unlicense |
| `sample.chm` | CHM | [mlocati/chm-lib](https://github.com/mlocati/chm-lib) `test/samples/main.chm` | MS-PL（见仓库 LICENSE-MS-PL.md） |
| `sample.sit` | StuffIt | [ssokolow/stuffit-test-files](https://github.com/ssokolow/stuffit-test-files) `build/testfile.stuffit7.win.sit` | CC0 / Public Domain |
| `sample.msi.gz` | MSI | [activescott/lessmsi](https://github.com/activescott/lessmsi) `src/Lessmsi.Tests/TestFiles/MsiInput/IviNetSharedComponents32_Fx20_1.3.0.msi`（gzip 压缩存储） | MIT（lessmsi 仓库） |
| `sample.msp` | MSP | [activescott/lessmsi](https://github.com/activescott/lessmsi) `.../MsiInput/SQL2008_AS.msp` | MIT（lessmsi 仓库） |
| `sample_nsis.exe` | NSIS 安装包 | 由 `nsis_sample.nsi` 使用 NSIS 3.10 `makensis.exe` 编译生成 | NSIS 生成物；源码见同目录 `nsis_sample.nsi` |

## 运行时自动生成的样本

以下格式由测试脚本在运行时用 `bin/` 自带工具生成，不需要样本文件：

- 7z / zip / tar / tar.gz / tar.bz2 / tar.xz / gzip / bzip2 / xz / wim / binhex / asar（`bin/x64/7z.exe`）
- cab（Windows `makecab.exe`）
- iso / pdf / mo / uu（脚本内置合成器）
- sqlite（`bin/sqlite3.exe`）
- qm（`bin/lconvert.exe`）
- FreeArc `.arc`（`bin/arc.exe`）
- zpaq（`bin/x64/zpaq.exe`）
- lzip / lzop（`bin/lzip.exe` / `bin/lzop.exe`）
- ARJ（`bin/arj.exe`，ARJ32 3.10 自带压缩功能）
- UHARC（`bin/UHARC04.EXE`）

## 尚未覆盖的格式

以下受支持格式未找到体积小、许可清晰且可稳定获取的样本，或当前移植版实现有限，暂未纳入：

- 安装包类：Inno Setup、InstallShield CAB、Wise、MSI 之外的其它专有安装器（需专有打包器或样本过大）
- 游戏/专有归档：ALZ（未找到明确许可的样本）、BMS 脚本相关游戏归档、RPA、RGSS、TTARCH、FSB、SFARK、DCP、DGCA、BCM、ISZ、UIF、DAA、CHD、PEA 等
- SWF（当前移植版仅列出内容，未完整实现逐对象提取）
- 音频/视频（依赖 `ffmpeg.exe`，需联网下载）

如后续找到合适样本，可按上表格式加入本目录并在 `tests/run-tests.ps1` 中新增 `Add-Fixture` / `Add-Case`。
