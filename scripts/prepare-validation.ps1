[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ValidationLayersRoot,
    [Parameter(Mandatory)][string]$VulkanHeadersRoot,
    [Parameter(Mandatory)][string]$SpirvHeadersRoot,
    [Parameter(Mandatory)][string]$SpirvToolsRoot,
    [Parameter(Mandatory)][string]$UtilityLibrariesRoot,
    [ValidateScript({ $_ -gt 0 })][int]$Parallelism=[Environment]::ProcessorCount
)
$ErrorActionPreference='Stop'
$projectRoot=Split-Path -Parent $PSScriptRoot
$sources=@{
    headers=(Resolve-Path -LiteralPath $VulkanHeadersRoot).Path.Replace('\','/')
    spirvHeaders=(Resolve-Path -LiteralPath $SpirvHeadersRoot).Path.Replace('\','/')
    spirvTools=(Resolve-Path -LiteralPath $SpirvToolsRoot).Path.Replace('\','/')
    utility=(Resolve-Path -LiteralPath $UtilityLibrariesRoot).Path.Replace('\','/')
    layer=(Resolve-Path -LiteralPath $ValidationLayersRoot).Path.Replace('\','/')
}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsRoot=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vsRoot){throw 'Visual Studio C++ tools are required.'}
Import-Module (Join-Path $vsRoot 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsRoot -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$cmakeTools=Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake'
$cmake=Join-Path $cmakeTools 'CMake/bin/cmake.exe'
$env:PATH="$(Join-Path $cmakeTools 'Ninja');$env:PATH"
$prefix=Join-Path $projectRoot 'out/dependencies/validation/install'
$components=@(
    @{Name='headers';Source=$sources.headers;HeaderOnly=$true;Options=@('-DVULKAN_HEADERS_ENABLE_TESTS=OFF')},
    @{Name='spirv-headers';Source=$sources.spirvHeaders;HeaderOnly=$true;Options=@('-DSPIRV_HEADERS_ENABLE_TESTS=OFF')},
    @{Name='utility';Source=$sources.utility;Options=@('-DBUILD_TESTS=OFF','-DVUL_CODEGEN=OFF')},
    @{Name='spirv-tools';Source=$sources.spirvTools;Options=@("-DSPIRV-Headers_SOURCE_DIR=$($sources.spirvHeaders)",'-DSPIRV_SKIP_TESTS=ON','-DSPIRV_WERROR=OFF')},
    @{Name='layer';Source=$sources.layer;Options=@('-DBUILD_TESTS=OFF','-DBUILD_WERROR=OFF','-DUSE_MIMALLOC=OFF','-DVVL_CODEGEN=OFF')}
)
$outputEncoding=[Console]::OutputEncoding
[Console]::OutputEncoding=[Text.Encoding]::GetEncoding([Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)
try {
    foreach($component in $components){
        $build=Join-Path $projectRoot "out/dependencies/validation/$($component.Name)-build"
        & $cmake -S $component.Source -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCMAKE_PREFIX_PATH=$prefix" @($component.Options)
        if($LASTEXITCODE -ne 0){throw "Configure $($component.Name) failed"}
        if(-not $component.HeaderOnly){
            & $cmake --build $build --parallel $Parallelism
            if($LASTEXITCODE -ne 0){throw "Build $($component.Name) failed"}
        }
        & $cmake --install $build
        if($LASTEXITCODE -ne 0){throw "Install $($component.Name) failed"}
    }
    Write-Output "Portable validation layer and SPIR-V tools ready: $prefix"
} finally { [Console]::OutputEncoding=$outputEncoding }
