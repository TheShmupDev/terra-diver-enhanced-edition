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
  ; Earlier installers placed the PS1 runtime here. Imported discs and saves use the user's profile.
  IfFileExists "$INSTDIR\playstation\runtime-id.txt" 0 keep_existing_files
    RMDir /r "$INSTDIR\playstation\runtime"
    Delete "$INSTDIR\playstation\runtime-id.txt"
    Delete "$INSTDIR\playstation\game.toml"
    RMDir "$INSTDIR\playstation"
    Delete "$INSTDIR\licenses\PlayStation-LICENSE"
    Delete "$INSTDIR\licenses\PlayStation-THIRD_PARTY_ATTRIBUTION.md"
  keep_existing_files:
  Delete "$INSTDIR\oubu\oubu.bin"
  Delete "$INSTDIR\oubu\oubu-web.bin"
  Delete "$INSTDIR\oubu\oubu-select.bin"
  RMDir "$INSTDIR\oubu"
  File /r "${PAYLOAD}/*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Terra Diver Playtest.lnk" "$INSTDIR\Terra Diver.exe" "" "$INSTDIR\Playtest.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayName" "Terra Diver Playtest"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayVersion" "${VERSION}"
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
  Delete "$INSTDIR\oubu\oubu.bin"
  Delete "$INSTDIR\oubu\oubu-web.bin"
  Delete "$INSTDIR\oubu\oubu-select.bin"
  RMDir "$INSTDIR\oubu"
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
