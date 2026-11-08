param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$env:TEMP = Join-Path $root 'temp'
$env:TMP = $env:TEMP
$env:VSCMD_SKIP_SENDTELEMETRY = '1'
New-Item -ItemType Directory -Path $env:TEMP -Force | Out-Null
$command = Get-Command cmake.exe -ErrorAction SilentlyContinue
$cmake = if ($command) { $command.Source } else { $null }
if (-not $cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($vs) {
            $candidate = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
            if (Test-Path -LiteralPath $candidate) { $cmake = $candidate }
        }
    }
}
if (-not $cmake) { throw 'Install Visual Studio C++ tools and CMake, or add cmake.exe to PATH.' }
$build = Join-Path $root 'build'
& $cmake -S $root -B $build -A x64
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
& $cmake --build $build --config $Configuration -- /m /p:TrackFileAccess=false
if ($LASTEXITCODE) { throw 'Build failed.' }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
& $ctest --test-dir $build -C $Configuration --output-on-failure
if ($LASTEXITCODE) { throw 'Tests failed.' }
$bin = Join-Path $root 'bin'
New-Item -ItemType Directory -Path $bin -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $build "$Configuration\PinyinModePortable.exe") -Destination $bin
Copy-Item -LiteralPath (Join-Path $build "$Configuration\StopPinyinMode.exe") -Destination (Join-Path $root 'StopPinyinMode.exe')
Write-Output "Build and tests passed. Executable: $bin\PinyinModePortable.exe"
Write-Output "Close tool: $root\StopPinyinMode.exe"
