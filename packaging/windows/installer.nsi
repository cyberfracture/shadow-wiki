Unicode true
RequestExecutionLevel user

!ifndef APP_SOURCE
  !error "APP_SOURCE is required"
!endif
!ifndef UNINSTALL_MANIFEST
  !error "UNINSTALL_MANIFEST is required"
!endif
!ifndef VERSION
  !define VERSION "0.1.0"
!endif
!ifndef OUTPUT_FILE
  !define OUTPUT_FILE "shadow-wiki-setup.exe"
!endif
!ifndef APP_ICON
  !error "APP_ICON is required"
!endif

Name "Shadow Wiki"
OutFile "${OUTPUT_FILE}"
Icon "${APP_ICON}"
UninstallIcon "${APP_ICON}"
InstallDir "$LOCALAPPDATA\Programs\Shadow Wiki"
InstallDirRegKey HKCU "Software\Shadow Wiki" "InstallDir"

Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Section "Shadow Wiki" SEC_MAIN
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "${APP_SOURCE}\*"
  WriteRegStr HKCU "Software\Shadow Wiki" "InstallDir" "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\Shadow Wiki"
  CreateShortcut "$SMPROGRAMS\Shadow Wiki\Shadow Wiki.lnk" "$INSTDIR\shadow-wiki.exe"
  CreateShortcut "$DESKTOP\Shadow Wiki.lnk" "$INSTDIR\shadow-wiki.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "DisplayName" "Shadow Wiki"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "Publisher" "Cyber System Technologies LLC"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "URLInfoAbout" "https://github.com/cyberfracture/shadow-wiki"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$DESKTOP\Shadow Wiki.lnk"
  Delete "$SMPROGRAMS\Shadow Wiki\Shadow Wiki.lnk"
  RMDir "$SMPROGRAMS\Shadow Wiki"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Shadow Wiki"
  DeleteRegValue HKCU "Software\Shadow Wiki" "InstallDir"
  DeleteRegKey /ifempty HKCU "Software\Shadow Wiki"
  !include "${UNINSTALL_MANIFEST}"
SectionEnd
