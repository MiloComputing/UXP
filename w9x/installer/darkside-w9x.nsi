; Installer for Darkside, the internet suite for Windows 9x, NT 3.51 and NT 4.0.
; ANSI NSIS (Unicode installers don't run on Windows 9x).
;   makensis -DSRCDIR=<packaged darkside dir> -DVERSION=<x.y.z> -DOUTFILE=<exe>
;            -DPLUGINDIR=<dir with w9xsetup.dll> darkside-w9x.nsi

Unicode false
SetCompressor /SOLID lzma
SetCompressorDictSize 8
RequestExecutionLevel admin

!ifndef SRCDIR
  !error "define SRCDIR"
!endif
!ifndef VERSION
  !define VERSION "0"
!endif
!ifndef OUTFILE
  !define OUTFILE "darkside-setup.exe"
!endif

!ifndef PLUGINDIR
  !error "define PLUGINDIR"
!endif
!addplugindir /x86-ansi "${PLUGINDIR}"

!define APPNAME "Darkside"
!define EXE "darkside.exe"
!define REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Darkside"
; Quick Launch: Darkside starts with Windows from here (DarksideQuickLaunch.jsm
; writes and reads the same value)
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define RUNVALUE "Darkside Quick Launch"
; the window class of a running Darkside (its remoting name + MessageWindow)
!define MSGWINDOW "darksideMessageWindow"

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "WinVer.nsh"

Var QuickLaunchBox
Var QuickLaunchOn
Var OldShell ; "3" on NT 3.51: no Start menu, desktop or tray. Asking for
             ; $DESKTOP or $SMPROGRAMS crashes there.

!macro FindShell
  ReadRegStr $OldShell HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion" "CurrentVersion"
  StrCpy $OldShell $OldShell 1
!macroend
!macro Progman COMMANDS
  StrCpy $0 '${COMMANDS}'
  w9xsetup::Progman
!macroend
!macro ProgmanItem COMMAND TITLE
  !insertmacro Progman '[AddItem($1\${COMMAND},"${TITLE}")]'
!macroend

Name "${APPNAME}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES\${APPNAME}"
InstallDirRegKey HKLM "${REGKEY}" "InstallLocation"
BrandingText "${APPNAME} ${VERSION}"

VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "${APPNAME}"
VIAddVersionKey "FileDescription" "${APPNAME} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Mozilla Public License 2.0"

!define MUI_ICON "${SRCDIR}\setup.ico"
!define MUI_UNICON "${SRCDIR}\setup.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${SRCDIR}\setup-side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${SRCDIR}\setup-side.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${SRCDIR}\setup-header.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TEXT "This will install ${APPNAME} ${VERSION}, an internet suite for Windows 95, 98 and Me and Windows NT 3.51 and 4.0: a web browser, mail and newsgroups, a web page editor, an address book and IRC chat.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${APPNAME}"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README-W9X.TXT"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${SRCDIR}\LICENSE.TXT"
!insertmacro MUI_PAGE_DIRECTORY
Page custom QuickLaunchPage QuickLaunchPageLeave
!define MUI_PAGE_CUSTOMFUNCTION_PRE CheckNotRunning
!insertmacro MUI_PAGE_INSTFILES
!define MUI_PAGE_CUSTOMFUNCTION_SHOW FinishPageShow
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Windows 9x has no private fonts, so Darkside registers its bundled fonts
; system-wide (AddFontResource), which keeps the files open until they are
; removed. Drop every registration of a font file before replacing or
; deleting it.
!macro UnloadFontFn PREFIX
Function ${PREFIX}UnloadFonts
  Push $0
  StrCpy $0 "$INSTDIR\fonts\TwemojiMozilla.ttf"
  w9xsetup::UnloadFont
  Pop $0
FunctionEnd
!macroend
!insertmacro UnloadFontFn ""
!insertmacro UnloadFontFn "un."

;; Quick Launch, as in the Netscape 7 and Mozilla 1.4 installers: the
;; choice is shown on every install, set as it is now
Function .onInit
  !insertmacro FindShell
  ; NT: the program folder, HKEY_LOCAL_MACHINE and the shortcuts for all users
  ; need rights. Without them setup would seem to work and leave no way to
  ; uninstall. On 9x everyone counts as an administrator.
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 != "Admin"
  ${AndIf} $0 != "Power"
    MessageBox MB_OK|MB_ICONSTOP "To install ${APPNAME}, log on as an administrator.$\r$\n$\r$\nWithout an administrator you can use the zip instead: unzip it into a folder of your own and run ${EXE}." /SD IDOK
    SetErrorLevel 5
    Quit
  ${EndIf}
  ${If} ${IsWinNT4}
  ${AndIf} ${AtMostServicePack} 5
    MessageBox MB_YESNO|MB_ICONEXCLAMATION "${APPNAME} was made for Windows NT 4.0 with Service Pack 6a, and this computer has an older one. It may not start.$\r$\n$\r$\nInstall anyway?" /SD IDYES IDYES +2
    Quit
  ${EndIf}

  ; Windows 95 and NT 3.51 don't come with msvcrt.dll, and Darkside can't
  ; start without it. A copy next to darkside.exe will do as well.
  StrCpy $0 "$INSTDIR\msvcrt.dll"
  w9xsetup::CheckCRT
  ${If} $0 != "ok"
    ${If} $0 == "old"
      StrCpy $1 "The file MSVCRT.DLL on this computer is too old for ${APPNAME}."
    ${Else}
      StrCpy $1 "${APPNAME} needs the file MSVCRT.DLL (Microsoft C Run-Time Library), which this computer doesn't have."
    ${EndIf}
    MessageBox MB_OK|MB_ICONSTOP "$1$\r$\n$\r$\nIt comes with Microsoft's Visual C++ 6.0 run-time files (VCREDIST.EXE, Microsoft article Q259403) and with many other programs. Install a recent version, restart Windows, and run this setup program again." /SD IDOK
    SetErrorLevel 6
    Quit
  ${EndIf}

  StrCpy $QuickLaunchOn ${BST_UNCHECKED}
  ReadRegStr $0 HKCU "${RUNKEY}" "${RUNVALUE}"
  ${If} $0 != ""
    StrCpy $QuickLaunchOn ${BST_CHECKED}
  ${EndIf}
FunctionEnd

Function QuickLaunchPage
  ${If} $OldShell == "3"
    Abort ; skips the page
  ${EndIf}
  !insertmacro MUI_HEADER_TEXT "Quick Launch" "Make ${APPNAME} start faster."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 60u "With Quick Launch, ${APPNAME} starts with Windows and stays in memory when you close its windows, so they open much faster. An icon by the clock opens Navigator, Mail && Newsgroups, Composer, the Address Book or IRC Chat.$\r$\n$\r$\nQuick Launch uses some memory all the time. You can turn it on or off later in Preferences, under Advanced, System."
  Pop $0
  ${NSD_CreateCheckbox} 0 70u 100% 12u "&Keep ${APPNAME} in memory to improve startup performance"
  Pop $QuickLaunchBox
  ${NSD_SetState} $QuickLaunchBox $QuickLaunchOn
  nsDialogs::Show
FunctionEnd

Function QuickLaunchPageLeave
  ${NSD_GetState} $QuickLaunchBox $QuickLaunchOn
FunctionEnd

; On NT 3.51 the keyboard can't leave the boxes on the last page. Go to the
; Finish button once the page is up.
Function FinishPageShow
  ${If} $OldShell == "3"
    ${NSD_CreateTimer} FinishPageFocus 200
  ${EndIf}
FunctionEnd

Function FinishPageFocus
  ${NSD_KillTimer} FinishPageFocus
  GetDlgItem $0 $HWNDPARENT 1
  SendMessage $HWNDPARENT ${WM_NEXTDLGCTL} $0 1
FunctionEnd

;; A running Darkside keeps its files open. With Quick Launch it can be
;; running with no window, so say where to find it.
Function CheckNotRunning
  check:
    FindWindow $0 "${MSGWINDOW}"
    ${If} $0 <> 0
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${APPNAME} is running. Close all of its windows first.$\r$\n$\r$\nIf Quick Launch is on, also right-click the ${APPNAME} icon by the clock and choose Exit ${APPNAME}.$\r$\n$\r$\nThen click Retry." IDRETRY check
      Quit
    ${EndIf}
FunctionEnd

Section "Install"
  SetOutPath "$INSTDIR"
  ; replace an earlier install cleanly; keep profiles (they live elsewhere)
  RMDir /r "$INSTDIR\browser"
  RMDir /r "$INSTDIR\defaults"
  Call UnloadFonts
  File /r "${SRCDIR}\*.*"
  Delete "$INSTDIR\setup.ico"
  Delete "$INSTDIR\setup-side.bmp"
  Delete "$INSTDIR\setup-header.bmp"

  WriteUninstaller "$INSTDIR\uninstall.exe"

  ${If} $OldShell == "3"
    ; a Program Manager group for all users. Its commands don't take quotes
    ; around a program with arguments, so use the short name.
    GetFullPathName /SHORT $1 "$INSTDIR"
    !insertmacro Progman '[DeleteGroup("${APPNAME}",1)]'
    !insertmacro Progman '[CreateGroup("${APPNAME}",1)]'
    !insertmacro ProgmanItem "${EXE}" "${APPNAME}"
    !insertmacro ProgmanItem "${EXE} -mail" "Mail & Newsgroups"
    !insertmacro ProgmanItem "${EXE} -edit" "Composer"
    !insertmacro ProgmanItem "${EXE} -chat" "IRC Chat"
    !insertmacro ProgmanItem "${EXE} -safe-mode" "${APPNAME} (Safe Mode)"
    !insertmacro ProgmanItem "${EXE} -profilemanager" "Profile Manager"
    !insertmacro ProgmanItem "uninstall.exe" "Uninstall ${APPNAME}"
    ; Program Manager came to the front, with Uninstall selected
    BringToFront
  ${Else}
    ; Setup used to make the shortcuts only for whoever installed: remove
    ; those first. On NT they are now for all users. Not on 9x: with user
    ; profiles off (the default), Windows 98 leaves All Users out of the Start menu.
    Delete "$DESKTOP\${APPNAME}.lnk"
    RMDir /r "$SMPROGRAMS\${APPNAME}"
    ${If} ${IsNT}
      SetShellVarContext all
    ${EndIf}
    CreateDirectory "$SMPROGRAMS\${APPNAME}"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${EXE}"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} Mail & Newsgroups.lnk" "$INSTDIR\${EXE}" "-mail"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} Composer.lnk" "$INSTDIR\${EXE}" "-edit"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} IRC Chat.lnk" "$INSTDIR\${EXE}" "-chat"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} (Safe Mode).lnk" "$INSTDIR\${EXE}" "-safe-mode"
    ; as Netscape 7 had under Utilities: the only way to the profiles on 9x
    CreateShortCut "$SMPROGRAMS\${APPNAME}\${APPNAME} Profile Manager.lnk" "$INSTDIR\${EXE}" "-profilemanager"
    CreateShortCut "$SMPROGRAMS\${APPNAME}\Uninstall ${APPNAME}.lnk" "$INSTDIR\uninstall.exe"
    CreateShortCut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${EXE}"
  ${EndIf}

  WriteRegStr HKLM "${REGKEY}" "DisplayName" "${APPNAME} ${VERSION}"
  WriteRegStr HKLM "${REGKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${REGKEY}" "DisplayIcon" "$INSTDIR\${EXE},0"
  WriteRegStr HKLM "${REGKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${REGKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${REGKEY}" "Publisher" "The Darkside project"
  WriteRegStr HKLM "${REGKEY}" "URLInfoAbout" "https://milocomputing.github.io/darkside/"
  WriteRegDWORD HKLM "${REGKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${REGKEY}" "NoRepair" 1

  ; Quick Launch: Darkside reads this value at startup and sets its
  ; preference to match
  ${If} $QuickLaunchOn == ${BST_CHECKED}
    WriteRegStr HKCU "${RUNKEY}" "${RUNVALUE}" '"$INSTDIR\${EXE}" -turbo'
  ${Else}
    DeleteRegValue HKCU "${RUNKEY}" "${RUNVALUE}"
  ${EndIf}
SectionEnd

; Setting Darkside as the default browser before Windows 2000 writes these for
; all users (nsWindowsShellService.cpp). Undo what still points here, or web
; links would start a program that is gone. Internet Explorer gets them.
!macro RestoreProtocol PROTO
  ReadRegStr $0 HKCR "${PROTO}\shell\open\command" ""
  StrLen $1 '"$INSTDIR\${EXE}"'
  StrCpy $0 $0 $1
  ${If} $0 == '"$INSTDIR\${EXE}"'
    ${If} $R2 != ""
      WriteRegStr HKCR "${PROTO}\shell\open\command" "" '"$R2" "%1"'
      WriteRegStr HKCR "${PROTO}\DefaultIcon" "" "$R2,0"
    ${Else}
      DeleteRegKey HKCR "${PROTO}\shell"
      DeleteRegKey HKCR "${PROTO}\DefaultIcon"
    ${EndIf}
  ${EndIf}
!macroend
!macro RestoreExt EXT
  ReadRegStr $0 HKCR "${EXT}" ""
  ${If} $0 == "DarksideHTML"
    ReadRegStr $1 HKCR "htmlfile\shell\open\command" ""
    ${If} $1 != ""
      WriteRegStr HKCR "${EXT}" "" "htmlfile"
    ${Else}
      DeleteRegValue HKCR "${EXT}" ""
    ${EndIf}
  ${EndIf}
!macroend

Function un.RestoreDefaultBrowser
  ReadRegStr $R2 HKLM "Software\Microsoft\Windows\CurrentVersion\App Paths\IEXPLORE.EXE" ""
  ${IfNot} ${FileExists} "$R2"
    StrCpy $R2 "$PROGRAMFILES\Plus!\Microsoft Internet\iexplore.exe"
    ${IfNot} ${FileExists} "$R2"
      StrCpy $R2 ""
    ${EndIf}
  ${EndIf}
  !insertmacro RestoreProtocol "http"
  !insertmacro RestoreProtocol "https"
  !insertmacro RestoreProtocol "ftp"
  !insertmacro RestoreExt ".htm"
  !insertmacro RestoreExt ".html"
  !insertmacro RestoreExt ".shtml"
  !insertmacro RestoreExt ".xht"
  !insertmacro RestoreExt ".xhtml"
  DeleteRegKey HKCR "DarksideHTML"
  DeleteRegKey HKCR "DarksideURL"
  ReadRegStr $0 HKLM "Software\Clients\StartMenuInternet" ""
  ${If} $0 == "DARKSIDE.EXE"
    DeleteRegValue HKLM "Software\Clients\StartMenuInternet" ""
  ${EndIf}
  DeleteRegKey HKLM "Software\Clients\StartMenuInternet\DARKSIDE.EXE"
FunctionEnd

Function un.onInit
  !insertmacro FindShell
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 != "Admin"
  ${AndIf} $0 != "Power"
    MessageBox MB_OK|MB_ICONSTOP "To remove ${APPNAME}, log on as an administrator." /SD IDOK
    Abort
  ${EndIf}
  FindWindow $0 "${MSGWINDOW}"
  ${If} $0 <> 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "${APPNAME} is running. Close all of its windows, and if Quick Launch is on, right-click the ${APPNAME} icon by the clock and choose Exit ${APPNAME}. Then run the uninstaller again." /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section "Uninstall"
  ; only remove the folder if it really holds Darkside
  Call un.UnloadFonts
  Call un.RestoreDefaultBrowser
  IfFileExists "$INSTDIR\${EXE}" 0 +2
    RMDir /r "$INSTDIR"
  ${If} $OldShell == "3"
    !insertmacro Progman '[DeleteGroup("${APPNAME}",1)]'
    BringToFront ; Program Manager covered the last page
  ${Else}
    Delete "$DESKTOP\${APPNAME}.lnk"
    RMDir /r "$SMPROGRAMS\${APPNAME}"
    ${If} ${IsNT}
      SetShellVarContext all
      Delete "$DESKTOP\${APPNAME}.lnk"
      RMDir /r "$SMPROGRAMS\${APPNAME}"
    ${EndIf}
  ${EndIf}
  DeleteRegValue HKCU "${RUNKEY}" "${RUNVALUE}"
  DeleteRegKey HKLM "${REGKEY}"
SectionEnd
