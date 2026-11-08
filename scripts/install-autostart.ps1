[CmdletBinding(SupportsShouldProcess)]
param()
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath (Join-Path $root 'bin\PinyinModePortable.exe'))) {
    throw 'Build the application first with scripts/build.ps1.'
}
$pwsh = Get-Command pwsh.exe -ErrorAction SilentlyContinue
$runtime = if ($pwsh) { $pwsh.Source } else { Join-Path $PSHOME 'powershell.exe' }
$destination = Join-Path ([Environment]::GetFolderPath('Startup')) 'PinyinModePortable.lnk'
if (Test-Path -LiteralPath $destination) { throw "Startup shortcut already exists: $destination. No file was changed." }
Write-Output "New startup shortcut: $destination; existing size: 0; expected size: less than 4 KiB."
Write-Output 'The shortcut must be in the Windows user Startup folder; application files and logs stay beside this project.'
if ($PSCmdlet.ShouldProcess($destination, 'Create current-user login shortcut')) {
    $shell = New-Object -ComObject WScript.Shell
    $link = $shell.CreateShortcut($destination)
    $link.TargetPath = $runtime
    $link.Arguments = "-NoLogo -NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$root\maintain.ps1`" -Resume"
    $link.WorkingDirectory = $root
    $link.Description = 'PinyinModePortable login startup and watchdog'
    $link.WindowStyle = 7
    $link.Save()
    Write-Output "Created $destination ($((Get-Item -LiteralPath $destination).Length) bytes)."
}
