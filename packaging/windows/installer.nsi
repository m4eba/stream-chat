; Installer of the folder that scripts/package-windows.sh makes, which passes
; VERSION (1.2.3), SOURCE (the folder) and OUTPUT. It installs for the current user,
; so it needs no administrator rights
Unicode true
!include MUI2.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!include WinVer.nsh
!include x64.nsh

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\StreamChat"

Name "Stream Chat"
OutFile "${OUTPUT}"
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma
SetCompressorDictSize 64
BrandingText "Stream Chat ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "Stream Chat"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "Stream Chat Setup"
VIAddVersionKey "LegalCopyright" "m4eba"

!define MUI_ICON "streamchat.ico"
!define MUI_UNICON "streamchat.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\StreamChat.exe"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Always this folder, also with /D=...: updating and uninstalling delete all of it.
; The app's data is in another one, %LOCALAPPDATA%\StreamChat
!macro SetFolder
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\StreamChat"
!macroend

; Windows doesn't let anyone write to a program that runs
!macro WaitUntilClosed PROGRAM
    ${If} ${FileExists} "$INSTDIR\${PROGRAM}"
        ${Do}
            ClearErrors
            FileOpen $0 "$INSTDIR\${PROGRAM}" a
            ${IfNot} ${Errors}
                FileClose $0
                ${ExitDo}
            ${EndIf}
            MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Stream Chat is running. Close it to continue." \
                /SD IDCANCEL IDRETRY +3
            SetErrorLevel 2
            Quit
        ${Loop}
    ${EndIf}
!macroend
!macro WaitUntilAllClosed
    !insertmacro WaitUntilClosed "StreamChat.exe"
    !insertmacro WaitUntilClosed "StreamChatWhisper.exe"
    !insertmacro WaitUntilClosed "StreamChatTranslator.exe"
!macroend

Function .onInit
    ${IfNot} ${RunningX64}
    ${OrIfNot} ${AtLeastWin10}
        MessageBox MB_OK|MB_ICONSTOP "Stream Chat needs a 64-bit Windows 10 or newer." /SD IDOK
        SetErrorLevel 2
        Quit
    ${EndIf}
    !insertmacro SetFolder
FunctionEnd

Function un.onInit
    !insertmacro SetFolder
FunctionEnd

Section
    !insertmacro WaitUntilAllClosed
    RMDir /r "$INSTDIR"  ; Files that the new version no longer has
    SetOutPath "$INSTDIR"
    File /r "${SOURCE}\*.*"
    WriteUninstaller "$INSTDIR\uninstall.exe"
    CreateShortcut "$SMPROGRAMS\Stream Chat.lnk" "$INSTDIR\StreamChat.exe"

    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Stream Chat"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\StreamChat.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "m4eba"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/m4eba/stream-chat"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" $0
SectionEnd

Section Uninstall
    !insertmacro WaitUntilAllClosed
    SetOutPath "$TEMP"  ; A folder in use can't be deleted
    RMDir /r "$INSTDIR"
    Delete "$SMPROGRAMS\Stream Chat.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
