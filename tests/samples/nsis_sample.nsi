OutFile "sample_nsis.exe"
InstallDir "$TEMP\UniExtractNsisTest"
RequestExecutionLevel user
Section
  SetOutPath "$INSTDIR"
  File "hello.txt"
SectionEnd
