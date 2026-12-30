#requires -Version 5.1
# Luanji: Seven Echoes - build script (PowerShell 5.1 and PowerShell 7 compatible)
# Builds a single self-contained Windows x64 executable with Zig (tested with Zig 0.14.1).
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1
#   powershell -ExecutionPolicy Bypass -File .\build.ps1 -Zig "C:\path\to\zig.exe"
# (ASCII-only on purpose: Windows PowerShell 5.1 reads BOM-less scripts as ANSI.)
param(
    [string]$Zig = $env:ZIG
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

if (-not $Zig) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { $Zig = $cmd.Source }
}
if (-not $Zig) {
    $candidates = @(
        (Join-Path $env:USERPROFILE 'zig\zig.exe'),
        (Join-Path $env:LOCALAPPDATA 'zig\zig.exe'),
        (Join-Path $env:ProgramFiles 'zig\zig.exe'),
        'C:\zig\zig.exe'
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath $c)) { $Zig = $c; break }
    }
}
if (-not $Zig -or -not (Test-Path -LiteralPath $Zig)) {
    throw 'zig not found. Install Zig 0.14.x, add it to PATH, pass -Zig <path>, or set the ZIG environment variable.'
}

# Keep Zig caches inside the repository (ignored by .gitignore) so the build does not
# depend on writable temp directories.
$cacheRoot = Join-Path $PSScriptRoot '.zig-cache'
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $cacheRoot 'global'
$env:ZIG_LOCAL_CACHE_DIR  = Join-Path $cacheRoot 'local'
New-Item -ItemType Directory -Force -Path $env:ZIG_GLOBAL_CACHE_DIR, $env:ZIG_LOCAL_CACHE_DIR | Out-Null

$src = @('src\main.cpp', 'src\game.cpp', 'src\render.cpp', 'src\audio.cpp')
foreach ($f in $src) { if (-not (Test-Path -LiteralPath $f)) { throw "Missing source file: $f" } }

$outDir = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$outExe = Join-Path $outDir 'PVEShooter.exe'
if (Test-Path -LiteralPath $outExe) { Remove-Item -LiteralPath $outExe -Force }

$zigArgs = @(
    'c++', '-target', 'x86_64-windows-gnu', '-O2', '-static', '-std=c++17',
    '-Wl,--subsystem,windows', '-Wl,--entry=mainCRTStartup'
) + $src + @('-o', $outExe, '-luser32', '-lgdi32', '-lwinmm')

& $Zig @zigArgs
if ($LASTEXITCODE -ne 0) { throw "Build failed (zig exit code $LASTEXITCODE)" }

$exe = Get-Item -LiteralPath $outExe
Write-Host ("BUILD OK -> {0} ({1:N0} bytes)" -f $exe.FullName, $exe.Length)
Write-Host 'Note: the output executable is unsigned (no code-signing certificate is included in this repository).'
