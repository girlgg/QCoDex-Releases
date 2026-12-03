[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$QtRoot,
    [int]$Parallelism = [Environment]::ProcessorCount
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$archivePath = (Resolve-Path -LiteralPath $Archive).Path
$kitPath = (Resolve-Path -LiteralPath $QtRoot).Path
$manifest = Get-Content -LiteralPath (Join-Path $projectRoot 'cmake/dependencies.json') -Raw | ConvertFrom-Json
$expectedHash = $manifest.qt.linguist_tools.sha256
if ((Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expectedHash) {
    throw 'Expected the official qttools-everywhere-src-6.12.0.tar.xz archive.'
}
$dependencyRoot = Join-Path $projectRoot 'out/dependencies'
$sourceRoot = Join-Path $dependencyRoot 'qttools-everywhere-src-6.12.0'
$buildRoot = Join-Path $projectRoot '.local/tasks/prepare-linguist'
$toolsRoot = Join-Path $dependencyRoot 'linguist'
New-Item -ItemType Directory -Force $dependencyRoot | Out-Null
if (-not (Test-Path -LiteralPath $sourceRoot)) {
    & tar -xf $archivePath -C $dependencyRoot
    if ($LASTEXITCODE -ne 0) { throw 'Qt tools extraction failed.' }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$cmake = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$env:PATH = (Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja') + ";$kitPath/bin;$env:PATH"
& $cmake -S $sourceRoot -B $buildRoot -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$kitPath" `
    "-DCMAKE_INSTALL_PREFIX=$toolsRoot" -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF `
    -DFEATURE_linguist=ON -DFEATURE_assistant=OFF -DFEATURE_designer=OFF -DFEATURE_qdoc=OFF `
    -DCMAKE_DISABLE_FIND_PACKAGE_WrapLibClang=ON -DFETCHCONTENT_FULLY_DISCONNECTED=ON
if ($LASTEXITCODE -ne 0) { throw 'Linguist configure failed.' }
& $cmake --build $buildRoot --target lrelease lupdate --parallel $Parallelism
if ($LASTEXITCODE -ne 0) { throw 'Linguist build failed.' }
New-Item -ItemType Directory -Force "$toolsRoot/bin" | Out-Null
foreach ($tool in @('lrelease','lupdate')) {
    Copy-Item -LiteralPath "$buildRoot/bin/$tool.exe" -Destination "$toolsRoot/bin/$tool.exe"
    & "$kitPath/bin/windeployqt.exe" --no-translations --no-compiler-runtime "$toolsRoot/bin/$tool.exe"
    if ($LASTEXITCODE -ne 0) { throw "Deployment of $tool failed." }
}
& (Join-Path $PSScriptRoot 'qt/clear-build.ps1') -Task 'prepare-linguist' -BuildDirectory $buildRoot
Write-Output "Qt Linguist tools: $toolsRoot/bin"
