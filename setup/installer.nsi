Unicode true
RequestExecutionLevel user
!include MUI2.nsh
!include FileFunc.nsh
Var StageOnly
!define APP_NAME "Terra Diver Enhanced Edition"
Name "${APP_NAME}"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\${APP_NAME}"
SetCompressor /SOLID lzma
!define MUI_ICON "${PAYLOAD}/TerraDiver.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${__FILEDIR__}/title-select-header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}/title-select-finish.bmp"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_NAME}.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open ${APP_NAME}"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/STAGE" $1
  ${IfNot} ${Errors}
    StrCpy $StageOnly "1"
    Return
  ${EndIf}
  ; Keep the existing install location when upgrading.
  ReadRegStr $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "InstallLocation"
  ${If} $0 != ""
    StrCpy $INSTDIR "$0"
  ${ElseIf} ${FileExists} "$LOCALAPPDATA\Terra Diver Playtest\Uninstall.exe"
    StrCpy $INSTDIR "$LOCALAPPDATA\Terra Diver Playtest"
  ${EndIf}
FunctionEnd
Section "Install"
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  ; The running launcher stages a complete installation before it closes.
  ${If} $StageOnly == "1"
    Goto copy_payload
  ${EndIf}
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
  copy_payload:
  File /r "${PAYLOAD}/*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  ${If} $StageOnly == "1"
    Return
  ${EndIf}
  WriteRegStr HKCU "Software\Classes\terradiver" "" "URL:Terra Diver Replay"
  WriteRegStr HKCU "Software\Classes\terradiver" "URL Protocol" ""
  WriteRegStr HKCU "Software\Classes\terradiver\shell\open\command" "" '"$INSTDIR\${APP_NAME}.exe" --watch-replay "%1"'
  Delete "$SMPROGRAMS\Terra Diver Playtest.lnk"
  ${If} ${FileExists} "$DESKTOP\Terra Diver Playtest.lnk"
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe" "" "$INSTDIR\TerraDiver.ico"
    Delete "$DESKTOP\Terra Diver Playtest.lnk"
  ${EndIf}
  Delete "$INSTDIR\Playtest.ico"
  Delete "$INSTDIR\Terra Diver.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayIcon" "$INSTDIR\TerraDiver.ico"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe" "" "$INSTDIR\TerraDiver.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  ReadRegStr $0 HKCU "Software\Classes\terradiver\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\${APP_NAME}.exe" --watch-replay "%1"'
    DeleteRegKey HKCU "Software\Classes\terradiver"
  ${EndIf}
  Delete "$DESKTOP\${APP_NAME}.lnk"
  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest"
  Delete "$INSTDIR\${APP_NAME}.exe"
  Delete "$INSTDIR\SDL3.dll"
  Delete "$INSTDIR\Inter-Regular.ttf"
  Delete "$INSTDIR\TerraDiver.ico"
  Delete "$INSTDIR\VERSION"
  Delete "$INSTDIR\upgrade.ps1"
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
