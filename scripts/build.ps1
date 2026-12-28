<#
.SYNOPSIS
    Configures and builds TradeView.dll (Win32, MSVC v143, static CRT).

.DESCRIPTION
    Finds a Visual Studio 2022 installation that has the C++ tools, finds CMake (on PATH, or the
    copy that ships with Visual Studio), then runs the 'x86' configuration from CMakeLists.txt.

    Output:  build\x86\bin\<Config>\TradeView.dll
             dist\TradeView.dll                      (Release only, next to dist\TradeView.ini)
             build\x86\host\<Config>\Freelancer.exe  (test host, unless -NoTests)

.EXAMPLE
    .\scripts\build.ps1
    .\scripts\build.ps1 -Config Debug
    .\scripts\build.ps1 -NoTests
    .\scripts\build.ps1 -Tools      (also builds fldata_dump.exe, the command-line data viewer)
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [switch]$NoTests,
    [switch]$Tools,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root 'build\x86'

if (-not (Test-Path (Join-Path $root 'third_party\imgui\imgui.cpp'))) {
    throw "third_party\imgui is missing. Run scripts\fetch-third-party.ps1 first."
}

# --- Visual Studio 2022 with the C++ tools ------------------------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found. Install Visual Studio 2022 or the Build Tools with 'Desktop development with C++'."
}
$vsPath = & $vswhere -products * -version '[17.0,18.0)' `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
if (-not $vsPath) {
    throw "No Visual Studio 2022 installation with the C++ tools (MSVC v143) was found."
}

# --- CMake -------------------------------------------------------------------------------------
$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $cmake = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (-not (Test-Path $cmake)) {
    throw "CMake not found on PATH or inside $vsPath."
}

if ($Clean -and (Test-Path $buildDir)) {
    Remove-Item -Recurse -Force $buildDir
}

$tests = if ($NoTests) { 'OFF' } else { 'ON' }
$buildTools = if ($Tools) { 'ON' } else { 'OFF' }
Write-Host "Visual Studio: $vsPath"
Write-Host "CMake:         $cmake"

& $cmake -S $root -B $buildDir -G 'Visual Studio 17 2022' -A Win32 -T v143 `
    "-DCMAKE_GENERATOR_INSTANCE=$vsPath" "-DTRADEVIEW_BUILD_TESTS=$tests" "-DTRADEVIEW_BUILD_TOOLS=$buildTools"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)." }

& $cmake --build $buildDir --config $Config -- /nologo /verbosity:minimal
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)." }

$dll = Join-Path $buildDir "bin\$Config\TradeView.dll"
Write-Host ""
Write-Host "Built $dll"
