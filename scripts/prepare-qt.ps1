[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ArchiveRoot,
    [ValidateSet('Release','Debug')][string]$Configuration='Release',
    [ValidateSet('qtbase','qtshadertools','qtsvg','qtdeclarative','qtimageformats')][string]$StartAt='qtbase',
    [ValidateScript({ $_ -gt 0 })][int]$Parallelism=[Environment]::ProcessorCount
)
$ErrorActionPreference = 'Stop'
$qcodexRoot = Split-Path -Parent $PSScriptRoot
$qtArchiveRoot = (Resolve-Path -LiteralPath $ArchiveRoot).Path
$dependencyRoot = Join-Path $qcodexRoot 'out/dependencies'
$qtSourceRoot = Join-Path $dependencyRoot 'qt-sources'
$dependencies = Get-Content -LiteralPath (Join-Path $qcodexRoot 'cmake/dependencies.json') -Raw | ConvertFrom-Json
$qtHeaderRoot = Join-Path $dependencyRoot "qt-inputs/Vulkan-Headers-$($dependencies.vulkan_headers.commit)"
$qtVariant = $Configuration.ToLowerInvariant()
$qtPrefix = Join-Path $qcodexRoot "out/dependencies/qt-vulkan/$qtVariant"
$qtBuildRoot = Join-Path $qcodexRoot ".local/tasks/prepare-qt/$qtVariant"
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$cmake = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$ninja = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja'
$env:PATH = "$ninja;$env:PATH"
$env:VSLANG = '1033'
$qtEncoding = [Console]::OutputEncoding
[Console]::OutputEncoding = [Text.Encoding]::GetEncoding([Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)
try {
    & $cmake "-DQCODEX_QT_ARCHIVE_ROOT=$qtArchiveRoot" "-DQCODEX_DEPENDENCY_ROOT=$dependencyRoot" -P (Join-Path $qcodexRoot 'cmake/PrepareQtInputs.cmake')
    if ($LASTEXITCODE -ne 0) { throw 'Fixed Qt source preparation failed.' }
    $qtModules = @('qtbase','qtshadertools','qtsvg','qtdeclarative','qtimageformats')
    foreach ($qtModule in ($qtModules | Select-Object -Skip ([Array]::IndexOf($qtModules, $StartAt)))) {
        $qtModuleSource = Join-Path $qtSourceRoot "$qtModule-everywhere-src-6.12.0"
        $qtModuleBuild = Join-Path $qtBuildRoot $qtModule
        $qtArguments = @('-S',$qtModuleSource,'-B',$qtModuleBuild,'-G','Ninja',
            "-DCMAKE_BUILD_TYPE=$Configuration", "-DCMAKE_INSTALL_PREFIX=$qtPrefix",
            "-DCMAKE_PREFIX_PATH=$qtPrefix", '-DCMAKE_CXX_SCAN_FOR_MODULES=OFF',
            "-DVulkan_INCLUDE_DIR=$qtHeaderRoot/include",
            '-DFETCHCONTENT_FULLY_DISCONNECTED=ON','-DQT_BUILD_TESTS=OFF',
            '-DQT_BUILD_EXAMPLES=OFF','-DBUILD_SHARED_LIBS=ON','-DQT_INSTALL_CONFIG_INFO_FILES=ON')
        if ($qtModule -eq 'qtbase') {
            $qtArguments += @('-DQT_FEATURE_vulkan=ON','-DQT_FEATURE_vkgen=ON',
                "-DVulkan_INCLUDE_DIR=$qtHeaderRoot/include",'-DQT_FEATURE_schannel=ON',
                "-DCMAKE_PROJECT_INCLUDE=$qcodexRoot/scripts/qt/vulkan-swapchain-finish.cmake")
        }
        if ($qtModule -eq 'qtdeclarative') {
            $qtArguments += "-DCMAKE_PROJECT_INCLUDE=$qcodexRoot/scripts/qt/vulkan-declarations.cmake"
        }
        & $cmake @qtArguments
        if ($LASTEXITCODE -ne 0) { throw "Qt $qtModule configure failed." }
        & $cmake --build $qtModuleBuild --parallel $Parallelism
        if ($LASTEXITCODE -ne 0) { throw "Qt $qtModule build failed." }
        & $cmake --install $qtModuleBuild
        if ($LASTEXITCODE -ne 0) { throw "Qt $qtModule install failed." }
    }
    & (Join-Path $PSScriptRoot 'qt/prepare-notices.ps1') -QtSourceRoot $qtSourceRoot -QtRoot $qtPrefix
    [ordered]@{ version='6.12.0'; configuration=$Configuration; vulkan=$true;
        source_archives=$dependencies.qt.source_archives; headers_commit=$dependencies.vulkan_headers.commit } | ConvertTo-Json -Depth 6 |
        Set-Content -LiteralPath (Join-Path $qtPrefix 'qcodex-kit.json') -Encoding utf8
    & (Join-Path $PSScriptRoot 'qt/clear-build.ps1') -Task 'prepare-qt' -BuildDirectory $qtBuildRoot
    Write-Output "Independent Vulkan-enabled Qt kit ready: $qtPrefix"
} finally { [Console]::OutputEncoding = $qtEncoding }
