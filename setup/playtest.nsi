Unicode true
RequestExecutionLevel user
!include MUI2.nsh
Name "Terra Diver Playtest"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Terra Diver Playtest"
SetCompressor /SOLID lzma
!define MUI_ICON "${PAYLOAD}/Playtest.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Terra Diver.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open Terra Diver setup"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Section "Install"
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "${PAYLOAD}/*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Terra Diver Playtest.lnk" "$INSTDIR\Terra Diver.exe" "" "$INSTDIR\Playtest.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayName" "Terra Diver Playtest"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayVersion" "0.3.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  Delete "$SMPROGRAMS\Terra Diver Playtest.lnk"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest"
  Delete "$INSTDIR\Terra Diver.exe"
  Delete "$INSTDIR\SDL3.dll"
  Delete "$INSTDIR\Inter-Regular.ttf"
  Delete "$INSTDIR\Playtest.ico"
  Delete "$INSTDIR\Start Here.txt"
  Delete "$INSTDIR\Game\TerraDiver.exe"
  Delete "$INSTDIR\Game\TerraDiverSTV.exe"
  Delete "$INSTDIR\Game\SDL3.dll"
  RMDir "$INSTDIR\Game"
  RMDir /r "$INSTDIR\playstation"
  Delete "$INSTDIR\licenses\*.txt"
  Delete "$INSTDIR\licenses\PlayStation-LICENSE"
  Delete "$INSTDIR\licenses\PlayStation-THIRD_PARTY_ATTRIBUTION.md"
  Delete "$INSTDIR\licenses\LICENSE"
  Delete "$INSTDIR\licenses\THIRD_PARTY.md"
  RMDir "$INSTDIR\licenses"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
