# Starts the app from the zip and from the installer, without the libraries of MSYS2.
# For CI: it installs and uninstalls Stream Chat for the current user.
# Usage: test-package-windows.ps1 <directory with the packages>
param([Parameter(Mandatory)][string]$Packages)
$ErrorActionPreference = 'Stop'
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"

function Test-App([string]$Directory) {
    foreach ($server in 'StreamChatWhisper', 'StreamChatTranslator') {
        & "$Directory\$server.exe" --help | Out-Null
        if ($LASTEXITCODE) { throw "$server failed with $LASTEXITCODE" }
    }
    # Must open its window and keep running
    $app = Start-Process "$Directory\StreamChat.exe" -PassThru
    for ($i = 0; $i -lt 30 -and $app.MainWindowTitle -ne 'Stream Chat'; $i++) {
        Start-Sleep 1
        $app.Refresh()
    }
    Start-Sleep 5
    $app.Refresh()
    if ($app.HasExited) { throw "StreamChat ended with $($app.ExitCode)" }
    if ($app.MainWindowTitle -ne 'Stream Chat') { throw 'StreamChat opened no window' }
    Stop-Process $app
    $app.WaitForExit()
}

function Invoke-Setup {
    $setup = Start-Process (Resolve-Path "$Packages\StreamChat-*-setup.exe") '/S' -Wait -PassThru
    if ($setup.ExitCode) { throw "The installer failed with $($setup.ExitCode)" }
}

'== Zip'
$unpacked = Join-Path ([IO.Path]::GetTempPath()) "streamchat-$PID"
Expand-Archive (Resolve-Path "$Packages\StreamChat-*.zip") $unpacked
Test-App "$unpacked\StreamChat"

'== Installer'
$installed = "$env:LOCALAPPDATA\Programs\StreamChat"
$shortcut = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Stream Chat.lnk"
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\StreamChat'
Invoke-Setup
Test-App $installed
if (!(Test-Path $shortcut) -or !(Test-Path $key)) { throw 'No shortcut or no entry in the installed apps' }

'== Update'
Set-Content "$installed\old-library.dll" 'of an older version'
Invoke-Setup
if (Test-Path "$installed\old-library.dll") { throw 'The update kept old files' }

'== Uninstall'
Start-Process "$installed\uninstall.exe" '/S' -Wait  # Goes on in a copy of itself
for ($i = 0; $i -lt 60 -and ((Test-Path $installed) -or (Test-Path $key)); $i++) { Start-Sleep 1 }
foreach ($path in $installed, $shortcut, $key) { if (Test-Path $path) { throw "Uninstalling left $path" } }
if (!(Test-Path "$env:LOCALAPPDATA\StreamChat")) { throw "Uninstalling deleted the user's data" }
'Works'
