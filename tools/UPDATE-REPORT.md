# Helper update report

Generated: 2026-12-29 20:10 (final, merged across update runs)

Base line: 343/343 files restored from https://update.bioruebe.com/uniextract/data/ (MD5 verified).

| Stage | Id | Name | Version | Status |
|---|---|---|---|---|
| upgrade | 7zip | 7-Zip | 19.00 -> 26.06 | OK |
| upgrade | unrar | UnRAR | 6.24 -> 7.30 | OK |
| upgrade | trid | TrID + definitions | 2.24 / TrIDDefs 2022-05-28 -> 2.48 / TrIDDefs 2026-12 | OK |
| upgrade | mediainfo | MediaInfo DLL | 21.03 -> 26.12 | OK (i386 build; UniExtract is 32-bit) |
| upgrade | sqlite | SQLite command-line tools | 3.43.2 -> 3.55.0 | OK |
| upgrade | xpdf | Xpdf command-line tools | 4.03 -> 4.06 | OK |
| upgrade | upx | UPX | 4.1.0 -> 5.3.1 | OK |
| upgrade | lessmsi | lessmsi | 1.6.1 mod -> 2.12.15 | OK (full DLL set required) |
| upgrade | innoextract | innoextract | (missing from upstream baseline) -> 1.9 | OK (added) |
| upgrade | unshield | Unshield | 1.4.d14d2e2 -> 1.7.0 | OK |
| upgrade | bsab | BSA Browser | 1.6.5 -> 1.13.1 | OK |
| upgrade | champollion | Champollion decompiler | 1.0.6 -> 1.3.2 | OK |
| upgrade | lconvert | Qt Linguist (lconvert) | 6.5.2 -> 6.12.1 (20261123) | OK |
| upgrade | plugin-asar | 7-Zip plugin: Asar7z | 1.3 -> 1.5 | OK |
| upgrade | plugin-edecoder | 7-Zip plugin: eDecoder | 1.20.4 -> 1.20.8 | OK |
| upgrade | plugin-iso7z | 7-Zip plugin: Iso7z | 1.8.4 -> 1.8.7 | OK |
| upgrade | plugin-py7z | 7-Zip plugin: Py7z | 1.1 -> 1.2.1 | OK |

## Verification results (tool output vs UniExtract2 log evaluation)

| Tool | Test | Result |
|---|---|---|
| 7-Zip 26.06 | `l -p -slt` encrypted detect ("Encrypted = +") | unchanged |
| 7-Zip 26.06 | `t -pWRONG` ("... Wrong password? : file") | unchanged |
| 7-Zip 26.06 | success ("Everything is Ok"), NSIS check ("Listing archive:") | unchanged |
| 7-Zip 26.06 | non-archive / missing volume ("ERROR: ... Cannot open the file as archive", "Is not archive") | **wording changed**: old "Open ERROR: Can not open the file as" -> now also "Cannot open the file as"; added to EvaluateLog |
| UnRAR 7.30 | `lt -p-` ("Flags: encrypted") | unchanged |
| UnRAR 7.30 | wrong password ("Incorrect password for <file>") | **wording changed** (was "The specified password is incorrect."); added to EvaluateLog |
| UnRAR 7.30 | missing volume ("You need to start extraction from a previous volume", "Cannot find volume") | unchanged; "Cannot find volume" added to EvaluateLog |
| UnRAR 7.30 | success ("All OK"), progress ("9%", "100%") | unchanged |
| TrID 2.48 | identification output format (" 22.9% (.EXE) ...") | unchanged |
| TrID 2.48 | `-v` switch | **behavior changed**: now prints version info. Extended info ("Related URL:") moved to `-e`; FileScan_Trid updated |
| TrID 2.48 | packaging | **changed**: PyInstaller build; full payload shipped in bin\trid\, old bin\trid.exe removed, definitions kept in bin\ (TrIDLib) and bin\trid\ (CLI) |
| lessmsi 2.12.15 | `l` | **changed**: now requires `-t <table>`; CheckLessmsi() updated to `l -t File` + empty-output check |
| lessmsi 2.12.15 | `x` extraction, progress "n/m" pattern | compatible |
| unshield 1.7.0 | flags `-d/-D/-O/x` | unchanged (verified via usage output) |
| unshield 1.7.0 | log messages "Try unshield_file_save_old()", "Failed to extract file", "Failed to read header" | present in binary |
| UPX 5.3.1 | `upx -d -k` | works, "Unpacked 1 file." |
| sqlite3 3.55.0 | `.dump` | works |
| Xpdf 4.06 | pdfdetach/pdftotext | works |
| MediaInfo 26.12 (i386) | MediaInfo_New/Open/Get/Inform API | same behaviour as 21.03 baseline (tested side by side, 32-bit process) |
| bsab 1.13.1 | `-e FILE DEST` (def\bsa.ini) | works |
| lconvert 6.12.1 | `lconvert FILE -o OUT` (def\qm.ini) | works (qm/ts roundtrip tested) |
| Champollion 1.3.2 | CLI start | works |
| Asar7z 1.5 + 7-Zip 26.06 | extract real .asar (x64 and x86 7z) | works |

## Notes

- `unrarw64.exe` is a RAR SFX **installer**; helpers.json was fixed to extract `UnRAR.exe` from it (the initial `kind: copy` shipped the installer binary as UnRAR.exe).
- www.rarlab.com was unreachable during parts of the run (network flakiness); the script now tries curl.exe first.
- `TrID_win64.zip` 404'd for the old bare-EXE layout; the new Inno Setup installer payload is handled by the new `inno` artifact kind.
- Updater caveat: the built-in UniExtractUpdater still syncs from the upstream server and may overwrite fork-upgraded binaries with upstream versions on an app update. Manage helper updates via tools/update-helpers.ps1.
