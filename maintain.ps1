param([switch]$Resume)
$ErrorActionPreference = 'Stop'
$taskRoot = $PSScriptRoot
$exe = Join-Path $taskRoot 'bin\PinyinModePortable.exe'
$pauseFlag = Join-Path $taskRoot 'paused.flag'
$logPath = Join-Path $taskRoot 'logs\watchdog.log'
$pidPath = Join-Path $taskRoot 'logs\watchdog.pid'
$env:TEMP = Join-Path $taskRoot 'temp'
$env:TMP = $env:TEMP
New-Item -ItemType Directory -Path (Split-Path -Parent $logPath), $env:TEMP -Force | Out-Null
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$mutex = [Threading.Mutex]::new($false, "Local\PinyinModePortable.Watchdog.$sid")
$ownsMutex = $false
function Write-WatchdogLog([string]$Message) {
    if ((Test-Path -LiteralPath $logPath) -and (Get-Item -LiteralPath $logPath).Length -gt 1MB) {
        Move-Item -LiteralPath $logPath -Destination "$logPath.old" -Force
    }
    Add-Content -LiteralPath $logPath -Value "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $Message" -Encoding utf8
}
function Find-SyncProcess {
    # Match the actual executable path, not just its name.
    @(Get-Process -Name PinyinModePortable -ErrorAction SilentlyContinue | Where-Object {
        try { $_.Path -eq $exe } catch { $false }
    }) | Select-Object -First 1
}
try {
    try { $ownsMutex = $mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $ownsMutex = $true }
    if (-not $ownsMutex) { return }
    Set-Content -LiteralPath $pidPath -Value $PID -Encoding utf8
    if ($Resume -and (Test-Path -LiteralPath $pauseFlag)) {
        Remove-Item -LiteralPath $pauseFlag -Force
    }
    Write-WatchdogLog "START watchdog PID=$PID; application=$exe"
    while (-not (Test-Path -LiteralPath $pauseFlag)) {
        $syncProcess = Find-SyncProcess
        if (-not $syncProcess) {
            if (-not (Test-Path -LiteralPath $exe)) {
                Write-WatchdogLog 'Executable missing; retry in 15 seconds'
                Start-Sleep -Seconds 15
                continue
            }
            $syncProcess = Start-Process -FilePath $exe -ArgumentList '--sync --no-tray' -WorkingDirectory $taskRoot -WindowStyle Hidden -PassThru
            Write-WatchdogLog "LAUNCH application PID=$($syncProcess.Id); waiting for user's Ctrl+Space selection"
        } else {
            Write-WatchdogLog "ATTACH existing application PID=$($syncProcess.Id)"
        }
        while (-not (Test-Path -LiteralPath $pauseFlag)) {
            if ($syncProcess.WaitForExit(2000)) { break }
        }
        if (Test-Path -LiteralPath $pauseFlag) { break }
        Write-WatchdogLog 'Application exited; restart after 2 seconds'
        Start-Sleep -Seconds 2
    }
    Write-WatchdogLog 'STOP requested; shutting down application'
    if (Test-Path -LiteralPath $exe) {
        $stop = Start-Process -FilePath $exe -ArgumentList '--stop' -WindowStyle Hidden -PassThru
        [void]$stop.WaitForExit(2000)
    }
    $remaining = Find-SyncProcess
    if ($remaining -and -not $remaining.WaitForExit(2000)) {
        Stop-Process -Id $remaining.Id -ErrorAction SilentlyContinue
    }
} catch {
    try { Write-WatchdogLog "ERROR $($_.Exception.Message)" } catch {}
    exit 1
} finally {
    if ($ownsMutex -and (Test-Path -LiteralPath $pidPath)) {
        if ((Get-Content -LiteralPath $pidPath -Raw).Trim() -eq [string]$PID) {
            Remove-Item -LiteralPath $pidPath -Force
        }
    }
    if ($ownsMutex) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
