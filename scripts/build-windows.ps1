param(
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [switch]$SkipTests
)
$ErrorActionPreference = 'Stop'
if (-not $VcpkgRoot) { $VcpkgRoot = Join-Path $HOME 'vcpkg' }
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw 'CMake is missing from PATH. Install CMake and MSVC Desktop C++ build tools first.'
}
$Vcpkg = Join-Path $VcpkgRoot 'vcpkg.exe'
if (-not (Test-Path $Vcpkg)) { throw "vcpkg.exe not found at $Vcpkg" }
$Repo = Split-Path -Parent $PSScriptRoot
function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
Push-Location $Repo
try {
    Invoke-Checked $Vcpkg @('install','jsoncpp','sdl3','freetype','harfbuzz','fribidi','utf8proc','--triplet','x64-windows')
    Invoke-Checked 'cmake' @('-S','.','-B','build','-A','x64',"-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot/scripts/buildsystems/vcpkg.cmake",'-DVCPKG_TARGET_TRIPLET=x64-windows')
    Invoke-Checked 'cmake' @('--build','build','--config','Release','--parallel')
    if (-not $SkipTests) { Invoke-Checked 'ctest' @('--test-dir','build','-C','Release','--output-on-failure') }
    Write-Host 'Brow ready: build\Release\brow-gallery.exe'
} finally { Pop-Location }
