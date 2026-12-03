[CmdletBinding()]
param([string]$BuildDirectory = 'out/tools/tracy', [int]$Parallelism = [Environment]::ProcessorCount)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$env:VSLANG = '1033'
$originalEncoding = [Console]::OutputEncoding
[Console]::OutputEncoding = [Text.Encoding]::GetEncoding([Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)
$cmakeTools = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake'
$cmake = Join-Path $cmakeTools 'CMake/bin/cmake.exe'
$env:PATH = "$(Join-Path $cmakeTools 'Ninja');$env:PATH"
Push-Location $projectRoot
try {
    & $cmake -S tools/tracy -B $BuildDirectory -G Ninja -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw 'Tracy tools configure failed.' }
    & $cmake --build $BuildDirectory --target tracy-capture tracy-csvexport --parallel $Parallelism
    if ($LASTEXITCODE -ne 0) { throw 'Tracy tools build failed.' }
    Write-Output "Headless Tracy 0.14.1 tools: $BuildDirectory/bin"
}
finally { Pop-Location; [Console]::OutputEncoding = $originalEncoding }
