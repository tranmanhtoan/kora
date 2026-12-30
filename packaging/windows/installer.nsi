Unicode true
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "${FILES}"

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_KEY}"
!define ZALO_KEY "Software\Classes\zalo"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${APP_DIR}"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "FileDescription" "${APP_NAME}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "MIT"

!ifdef SIGN
!uninstfinalize '${SIGN} "%1"' = 0
!endif

Var Update
Var NoShortcuts

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${ART}\header.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "${ART}\header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${ART}\wizard.bmp"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_SLUG}.exe"

!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipOnUpdate
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipOnUpdate
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipOnUpdate
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Vietnamese"
!insertmacro MUI_LANGUAGE "English"

LangString ProgramSection ${LANG_VIETNAMESE} "${APP_NAME}"
LangString ProgramSection ${LANG_ENGLISH} "${APP_NAME}"
LangString StartMenuSection ${LANG_VIETNAMESE} "Lối tắt trong menu Start"
LangString StartMenuSection ${LANG_ENGLISH} "Start menu shortcut"
LangString DesktopSection ${LANG_VIETNAMESE} "Lối tắt ngoài màn hình"
LangString DesktopSection ${LANG_ENGLISH} "Desktop shortcut"
LangString LinkSection ${LANG_VIETNAMESE} "Mở liên kết zalo:// bằng ${APP_NAME}"
LangString LinkSection ${LANG_ENGLISH} "Open zalo:// links with ${APP_NAME}"
LangString Running ${LANG_VIETNAMESE} "${APP_NAME} đang chạy. Hãy thoát ${APP_NAME} (nhấp chuột phải vào biểu tượng ở khay hệ thống, chọn Thoát) rồi bấm Thử lại."
LangString Running ${LANG_ENGLISH} "${APP_NAME} is running. Quit ${APP_NAME} (right-click its tray icon, choose Quit), then press Retry."
LangString RemoveProgram ${LANG_VIETNAMESE} "Gỡ ${APP_NAME}"
LangString RemoveProgram ${LANG_ENGLISH} "Remove ${APP_NAME}"
LangString RemoveData ${LANG_VIETNAMESE} "Xóa cả tin nhắn, tệp và cài đặt trên máy này"
LangString RemoveData ${LANG_ENGLISH} "Also delete messages, files and settings on this computer"

!macro WaitUntilClosed UN
Function ${UN}WaitUntilClosed
  check:
  IfFileExists "$INSTDIR\${APP_SLUG}.exe" 0 closed
  ClearErrors
  FileOpen $0 "$INSTDIR\${APP_SLUG}.exe" a
  IfErrors running
  FileClose $0
  Goto closed
  running:
  MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(Running)" /SD IDCANCEL IDRETRY check
  SetErrorLevel 3
  Quit
  closed:
FunctionEnd
!macroend
!insertmacro WaitUntilClosed ""
!insertmacro WaitUntilClosed "un."

Section "$(ProgramSection)" SecProgram
  SectionIn RO
  Call WaitUntilClosed
  ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $0 == $INSTDIR
  ${AndIf} ${FileExists} "$INSTDIR\uninstall.exe"
    ExecWait '"$INSTDIR\uninstall.exe" /S /UPGRADE _?=$INSTDIR'
  ${EndIf}
  !insertmacro InstallFiles
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "${APP_DIR}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${APP_SLUG}.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" ${SIZE_KIB}
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "$(StartMenuSection)" SecStartMenu
  ${If} $NoShortcuts != 1
    CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_SLUG}.exe"
  ${EndIf}
SectionEnd

Section /o "$(DesktopSection)" SecDesktop
  ${If} $NoShortcuts != 1
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_SLUG}.exe"
  ${EndIf}
SectionEnd

Section /o "$(LinkSection)" SecLink
  ReadRegStr $0 HKCU "${ZALO_KEY}\shell\open\command" ""
  ${If} $0 != '"$INSTDIR\${APP_SLUG}.exe" "%1"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "PreviousLinkCommand" "$0"
  ${EndIf}
  WriteRegStr HKCU "${ZALO_KEY}" "" "URL:zalo"
  WriteRegStr HKCU "${ZALO_KEY}" "URL Protocol" ""
  WriteRegStr HKCU "${ZALO_KEY}\shell\open\command" "" '"$INSTDIR\${APP_SLUG}.exe" "%1"'
SectionEnd

Function .onInit
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/NOSHORTCUTS" $R1
  ${IfNot} ${Errors}
    StrCpy $NoShortcuts 1
  ${EndIf}
  ClearErrors
  ${GetOptions} $R0 "/UPDATE" $R1
  ${IfNot} ${Errors}
    StrCpy $Update 1
    StrCpy $NoShortcuts 1
    SetAutoClose true
  ${EndIf}
  ClearErrors
  ${GetOptions} $R0 "/WAITPID=" $R1
  ${IfNot} ${Errors}
    System::Call 'kernel32::OpenProcess(i 0x00100000, i 0, i R1) p .R2'
    ${If} $R2 P<> 0
      System::Call 'kernel32::WaitForSingleObject(p R2, i 60000)'
      System::Call 'kernel32::CloseHandle(p R2)'
    ${EndIf}
  ${EndIf}
FunctionEnd

Function SkipOnUpdate
  ${If} $Update == 1
    Abort
  ${EndIf}
FunctionEnd

Function .onInstSuccess
  ${If} $Update == 1
    Exec '"$INSTDIR\${APP_SLUG}.exe"'
  ${EndIf}
FunctionEnd

Section "un.$(RemoveProgram)" UnProgram
  SectionIn RO
  Call un.WaitUntilClosed
  !insertmacro RemoveFiles
  Delete "$INSTDIR\uninstall.exe"
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/UPGRADE" $R1
  ${IfNot} ${Errors}
    Return
  ${EndIf}
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  ReadRegStr $0 HKCU "${ZALO_KEY}\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\${APP_SLUG}.exe" "%1"'
    ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "PreviousLinkCommand"
    ${If} $1 == ""
      DeleteRegKey HKCU "${ZALO_KEY}"
    ${Else}
      WriteRegStr HKCU "${ZALO_KEY}\shell\open\command" "" "$1"
    ${EndIf}
  ${EndIf}
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "${APP_DIR}"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run" "${APP_DIR}"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd

Section /o "un.$(RemoveData)" UnData
  RMDir /r "$APPDATA\${APP_DIR}"
  RMDir /r "$LOCALAPPDATA\${APP_DIR}"
SectionEnd

Function un.onInit
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/DELETEDATA" $R1
  ${IfNot} ${Errors}
    SectionSetFlags ${UnData} ${SF_SELECTED}
  ${EndIf}
FunctionEnd
