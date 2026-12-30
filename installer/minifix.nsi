; SPDX-License-Identifier: GPL-3.0-only
; makensis -DEXE=path\MiniFix.exe -DOUT=path\MiniFix-Setup.exe installer/minifix.nsi
Unicode true
SetCompressor /SOLID lzma
!include MUI2.nsh
!include x64.nsh
!include WinVer.nsh

!ifndef VERSION
  !define VERSION 1.1.0
!endif
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniFix"

Name "MiniFix"
OutFile "${OUT}"
; Only for the current user, so no administrator rights are needed.
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\MiniFix"
InstallDirRegKey HKCU "Software\MiniFix" "InstallDir"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "MiniFix"
VIAddVersionKey "FileDescription" "MiniFix Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Free software under the GNU GPL, version 3"

!define MUI_ICON "..\assets\minifix.ico"
!define MUI_UNICON "..\assets\minifix.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\MiniFix.exe"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"
!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "Russian"

LangString NeedWin11 ${LANG_ENGLISH} "MiniFix needs 64-bit Windows 11."
LangString NeedWin11 ${LANG_TURKISH} "MiniFix için 64 bit Windows 11 gerekir."
LangString NeedWin11 ${LANG_SPANISH} "MiniFix necesita Windows 11 de 64 bits."
LangString NeedWin11 ${LANG_RUSSIAN} "Для MiniFix нужна 64-разрядная Windows 11."

!macro CloseMiniFix
  FindWindow $0 "MiniFixWindow"
  ${If} $0 <> 0
    System::Call 'user32::RegisterWindowMessage(t "MiniFix.Quit") i .r1'
    SendMessage $0 $1 0 0 /TIMEOUT=5000
    Sleep 700
  ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin11}
    MessageBox MB_ICONSTOP "$(NeedWin11)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
FunctionEnd

Section
  !insertmacro CloseMiniFix
  SetOutPath "$INSTDIR"
  File "/oname=MiniFix.exe" "${EXE}"
  File "/oname=LICENSE.txt" "..\LICENSE"
  File "/oname=TRADEMARK.md" "..\TRADEMARK.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\MiniFix.lnk" "$INSTDIR\MiniFix.exe"
  WriteRegStr HKCU "Software\MiniFix" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "DisplayName" "MiniFix"
  WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\MiniFix.exe"
  WriteRegStr HKCU "${UNKEY}" "Publisher" "MiniFix"
  WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNKEY}" "EstimatedSize" 800
  WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNKEY}" "NoRepair" 1
SectionEnd

; The settings in %APPDATA%\MiniFix stay, so profiles survive a new installation.
Section "Uninstall"
  !insertmacro CloseMiniFix
  Delete "$INSTDIR\MiniFix.exe"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\TRADEMARK.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\MiniFix.lnk"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "MiniFix"
  DeleteRegKey HKCU "${UNKEY}"
  DeleteRegKey HKCU "Software\MiniFix"
SectionEnd
