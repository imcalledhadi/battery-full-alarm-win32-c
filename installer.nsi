Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"

!define APPNAME "Battery Full Alarm"
!define APPEXE "BatteryFullAlarm.exe"
!define COMPANY "Abdul Hadi"
!define VERSION "1.5.0"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\BatteryFullAlarm"
!define WM_QUITAPP 32867

Name "${APPNAME}"
OutFile "BatteryFullAlarm_Setup.exe"
InstallDir "$PROGRAMFILES\${APPNAME}"
InstallDirRegKey HKLM "Software\BatteryFullAlarm" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "${APPNAME} ${VERSION}"

VIProductVersion "1.5.0.0"
VIAddVersionKey "ProductName" "${APPNAME}"
VIAddVersionKey "CompanyName" "${COMPANY}"
VIAddVersionKey "FileDescription" "${APPNAME} Setup"
VIAddVersionKey "FileVersion" "1.5.0.0"
VIAddVersionKey "ProductVersion" "1.5.0.0"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 ${COMPANY}"

!define MUI_ICON "app.ico"
!define MUI_UNICON "app.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Launch ${APPNAME}"
!define MUI_FINISHPAGE_RUN_FUNCTION LaunchApp

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function LaunchApp
  SetShellVarContext all
  Exec '"$WINDIR\explorer.exe" "$DESKTOP\${APPNAME}.lnk"'
FunctionEnd

Section "Install"
  SetShellVarContext all
  FindWindow $0 "BatteryFullAlarmMain" ""
  IntCmp $0 0 +3
    SendMessage $0 ${WM_QUITAPP} 0 0
    Sleep 800
  SetOutPath "$INSTDIR"
  File "${APPEXE}"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\${APPNAME}"
  CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
  CreateShortcut "$SMPROGRAMS\${APPNAME}\Uninstall ${APPNAME}.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${APPEXE}"
  Delete "$SMSTARTUP\${APPNAME}.lnk"
  CreateShortcut "$INSTDIR\${APPNAME} (background).lnk" "$INSTDIR\${APPEXE}" "/background"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Run" "BatteryFullAlarm" '"$INSTDIR\${APPEXE}" /background'
  WriteRegStr HKLM "Software\BatteryFullAlarm" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKLM "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTKEY}" "Publisher" "${COMPANY}"
  WriteRegStr HKLM "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APPEXE},0"
  WriteRegStr HKLM "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKLM "${UNINSTKEY}" "EstimatedSize" "$0"
  nsExec::Exec 'schtasks /create /tn "BatteryFullAlarm" /tr "\"$INSTDIR\${APPEXE}\" /background" /sc onlogon /rl limited /f'
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${APPNAME} (background).lnk"'
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  FindWindow $0 "BatteryFullAlarmMain" ""
  IntCmp $0 0 +3
    SendMessage $0 ${WM_QUITAPP} 0 0
    Sleep 800
  nsExec::Exec 'schtasks /delete /tn "BatteryFullAlarm" /f'
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "BatteryFullAlarm"
  Delete "$INSTDIR\${APPEXE}"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$INSTDIR\${APPNAME} (background).lnk"
  RMDir "$INSTDIR"
  Delete "$DESKTOP\${APPNAME}.lnk"
  Delete "$SMSTARTUP\${APPNAME}.lnk"
  Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
  Delete "$SMPROGRAMS\${APPNAME}\Uninstall ${APPNAME}.lnk"
  RMDir "$SMPROGRAMS\${APPNAME}"
  DeleteRegValue HKLM "Software\Microsoft\Windows\CurrentVersion\Run" "BatteryFullAlarm"
  DeleteRegKey HKLM "${UNINSTKEY}"
  DeleteRegKey HKLM "Software\BatteryFullAlarm"
  DeleteRegKey HKCU "Software\BatteryFullAlarm"
SectionEnd
