[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [switch]$Fresh,
    [ValidateScript({ $_ -gt 0 })]
    [int]$Parallelism = [Environment]::ProcessorCount,
    [string]$BuildDirectory,
    [string]$QtRoot = $env:QCODEX_QT_ROOT,
    [string]$LinguistRoot,
    [string]$FbxSdkRoot = $env:QCODEX_FBX_SDK_ROOT,
    [string]$OptixArchive = $env:QCODEX_OPTIX_ARCHIVE,
    [string]$CudaArchive = $env:QCODEX_CUDA_ARCHIVE
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$preset = "windows-$($Configuration.ToLowerInvariant())"
$buildScope = if ($BuildDirectory) { $BuildDirectory } else { "out/build/$preset" }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio Installer was not found. Install Visual Studio C++ tools and Windows SDK.'
}

$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or -not $vsRoot) {
    throw 'An x64 MSVC toolchain was not found.'
}

Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$env:VSLANG = '1033'

$cmakeTools = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake'
$cmake = Join-Path $cmakeTools 'CMake/bin/cmake.exe'
$ninjaDirectory = Join-Path $cmakeTools 'Ninja'
if (-not (Test-Path -LiteralPath $cmake) -or -not (Test-Path -LiteralPath (Join-Path $ninjaDirectory 'ninja.exe'))) {
    throw 'Install the Visual Studio C++ CMake tools component (CMake and Ninja).'
}
$env:PATH = "$ninjaDirectory;$env:PATH"

$originalOutputEncoding = [Console]::OutputEncoding
# Keep CMake's compiler prefix probe and Ninja's /showIncludes stream in UTF-8.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Push-Location $projectRoot
try {
    $configureArguments = @('--preset', $preset)
    if ($BuildDirectory) { $configureArguments += @('-B', $BuildDirectory) }
    $dependencyPaths = [ordered]@{
        QCODEX_QT_ROOT = $QtRoot
        QCODEX_LINGUIST_ROOT = $LinguistRoot
        QCODEX_FBX_SDK_ROOT = $FbxSdkRoot
        QCODEX_OPTIX_ARCHIVE = $OptixArchive
        QCODEX_CUDA_ARCHIVE = $CudaArchive
    }
    foreach ($dependency in $dependencyPaths.GetEnumerator()) {
        if ($dependency.Value) {
            $dependencyPath = (Resolve-Path -LiteralPath $dependency.Value).Path.Replace('\','/')
            $configureArguments += "-D$($dependency.Key)=$dependencyPath"
        }
    }
    if ($Fresh) { $configureArguments += '--fresh' }
    & $cmake @configureArguments
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }
    $buildArguments = if ($BuildDirectory) { @('--build', $BuildDirectory, '--target', 'qcodex') } else { @('--build', '--preset', $preset, '--target', 'qcodex') }
    $buildArguments += @('--parallel', $Parallelism)
    & $cmake @buildArguments
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }

    $buildRoot = [IO.Path]::GetFullPath($buildScope, $projectRoot)
    $binary = Join-Path $buildRoot 'bin/QCoDex.exe'
    $updater = Join-Path $buildRoot 'portable-tools/QCoDex-Updater.exe'
    Write-Output "Built $binary and QCoDex-Cmd.exe"
    Write-Output "Built portable updater $updater"
}
finally {
    Pop-Location
    [Console]::OutputEncoding = $originalOutputEncoding
}
