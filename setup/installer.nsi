Unicode true
RequestExecutionLevel user
!include MUI2.nsh
!include FileFunc.nsh
Var StageOnly
Var RegisteredInstall
Var FolderError
!define APP_NAME "Terra Diver Enhanced Edition"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\TerraDiverPlaytest"
Name "${APP_NAME}"
OutFile "${OUTPUT}"
; Leave unset until .onInit so an explicit /D is never mistaken for a default.
InstallDir ""
SetCompressor /SOLID lzma
!define MUI_ICON "${PAYLOAD}/TerraDiver.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${__FILEDIR__}/title-select-header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${__FILEDIR__}/title-select-finish.bmp"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_NAME}.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open ${APP_NAME}"
!define MUI_DIRECTORYPAGE_TEXT_TOP "Choose a new or empty folder, or keep your existing Terra Diver location."
!define MUI_PAGE_CUSTOMFUNCTION_PRE DirectoryPre
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirectoryLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  SetShellVarContext current
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/STAGE" $1
  ${IfNot} ${Errors}
    ; The updater always supplies /S /STAGE /D=<empty staging folder>.
    ${IfNot} ${Silent}
      SetErrorLevel 2
      Abort
    ${EndIf}
    StrCpy $StageOnly "1"
    ${If} $INSTDIR == ""
    ${OrIf} $INSTDIR == "$LOCALAPPDATA\${APP_NAME}"
    ${OrIf} $INSTDIR == "$PROFILE\Games\${APP_NAME}"
      SetErrorLevel 2
      Abort
    ${EndIf}
    Return
  ${EndIf}
  ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 != ""
    GetFullPathName $RegisteredInstall "$0"
  ${EndIf}
  ; /D is already in $INSTDIR when supplied. Only suggest a folder if absent.
  ${If} $INSTDIR == ""
    ${If} $RegisteredInstall != ""
      StrCpy $INSTDIR "$RegisteredInstall"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\${APP_NAME}\Uninstall.exe"
    ${AndIf} ${FileExists} "$LOCALAPPDATA\${APP_NAME}\${APP_NAME}.exe"
      StrCpy $INSTDIR "$LOCALAPPDATA\${APP_NAME}"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\Terra Diver Playtest\Uninstall.exe"
      StrCpy $INSTDIR "$LOCALAPPDATA\Terra Diver Playtest"
    ${Else}
      StrCpy $INSTDIR "$PROFILE\Games\${APP_NAME}"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function DirectoryPre
  ${If} $StageOnly == "1"
    Abort
  ${EndIf}
FunctionEnd

Function DirectoryLeave
  Call ValidateInstallFolder
  ${If} $FolderError != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$FolderError"
    Abort
  ${EndIf}
FunctionEnd

Function ValidateInstallFolder
  StrCpy $FolderError "Choose a folder on a local drive, for example C:\Users\YourName\Games."
  ; Normalize lexically; a folder and its parent need not exist yet.
  StrCpy $0 "$INSTDIR" 2 1
  ${If} $0 != ":\"
    Return
  ${EndIf}
  StrCpy $0 "$INSTDIR"
  System::Call 'kernel32::GetFullPathNameW(w r0, i ${NSIS_MAX_STRLEN}, w .r2, p 0) i.r1'
  ${If} $1 = 0
  ${OrIf} $1 >= ${NSIS_MAX_STRLEN}
    StrCpy $FolderError "Windows could not read that path. Choose a shorter local folder."
    Return
  ${EndIf}
  StrCpy $0 "$2" 3
  ${If} $2 == $0
    StrCpy $FolderError "Choose a dedicated folder, not the drive root."
    Return
  ${EndIf}
  System::Call 'kernel32::GetDriveTypeW(w r0) i.r1'
  ${If} $1 <> 2
  ${AndIf} $1 <> 3
    StrCpy $FolderError "Choose a folder on a local fixed or removable drive."
    Return
  ${EndIf}
  StrCpy $0 "$2"
  System::Call 'kernel32::GetFileAttributesW(w r0) i.r1 ?e'
  Pop $3
  ${If} $1 = -1
    ; INVALID_FILE_ATTRIBUTES is a DWORD, and normal for a folder not yet created.
    ${If} $3 <> 2
    ${AndIf} $3 <> 3
      StrCpy $FolderError "Windows could not access that folder. Choose a folder you can write to."
      Return
    ${EndIf}
  ${Else}
    IntOp $0 $1 & 0x410
    ${If} $0 <> 16
      StrCpy $FolderError "Choose a folder, not a file, junction or symbolic link."
      Return
    ${EndIf}
  ${EndIf}
  StrCpy $0 "$2" 1 -1
  ${If} $0 == "\"
    StrCpy $2 "$2" -1
  ${EndIf}
  StrCpy $INSTDIR "$2"
  StrCpy $FolderError "Choose a new or empty folder, or the folder of an existing Terra Diver installation."
  ${DirState} "$INSTDIR" $0
  ${If} $0 == 1
    ${If} $StageOnly == "1"
      Return
    ${EndIf}
    ${If} ${FileExists} "$INSTDIR\Uninstall.exe"
      ${If} ${FileExists} "$INSTDIR\${APP_NAME}.exe"
      ${OrIf} ${FileExists} "$INSTDIR\Terra Diver.exe"
        StrCpy $FolderError ""
      ${EndIf}
    ${EndIf}
    Return
  ${EndIf}
  StrCpy $FolderError ""
FunctionEnd

Section "Install"
  SetShellVarContext current
  ; The directory page is skipped in silent installations; check here too.
  Call ValidateInstallFolder
  ${If} $FolderError != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$FolderError" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
  ClearErrors
  SetOutPath "$INSTDIR"
  ${If} ${Errors}
    MessageBox MB_OK|MB_ICONEXCLAMATION "Setup cannot write to this folder. Choose a folder your account can write to." /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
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
  ${OrIf} ${FileExists} "$DESKTOP\${APP_NAME}.lnk"
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe" "" "$INSTDIR\TerraDiver.ico"
    Delete "$DESKTOP\Terra Diver Playtest.lnk"
  ${EndIf}
  Delete "$INSTDIR\Playtest.ico"
  Delete "$INSTDIR\Terra Diver.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\TerraDiver.ico"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe" "" "$INSTDIR\TerraDiver.ico"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  ReadRegStr $0 HKCU "Software\Classes\terradiver\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\${APP_NAME}.exe" --watch-replay "%1"'
    DeleteRegKey HKCU "Software\Classes\terradiver"
  ${EndIf}
  ; An older copy may remain after choosing another folder in Setup.
  ; Its uninstaller must not remove the newer copy's registration/shortcuts.
  ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 == "$INSTDIR"
    Delete "$DESKTOP\${APP_NAME}.lnk"
    Delete "$SMPROGRAMS\${APP_NAME}.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
  ${EndIf}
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
