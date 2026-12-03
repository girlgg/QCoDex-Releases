[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$QtSourceRoot,
    [Parameter(Mandatory)][string]$QtRoot
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$sourceRoot = (Resolve-Path -LiteralPath $QtSourceRoot).Path
$kitRoot = (Resolve-Path -LiteralPath $QtRoot).Path
$qt = (Get-Content -Raw -LiteralPath (Join-Path $projectRoot 'cmake/dependencies.json') | ConvertFrom-Json).qt
$destination = Join-Path $kitRoot 'licenses/qt'
New-Item -ItemType Directory -Path $destination -Force | Out-Null
foreach ($component in $qt.source_archives) {
    $source = Join-Path $sourceRoot "$($component.component)-everywhere-src-$($component.version)"
    $licenses = Join-Path $source 'LICENSES'
    if (-not (Test-Path -LiteralPath $licenses -PathType Container)) {
        throw "Missing fixed Qt component license texts: $licenses"
    }
    $module = Join-Path $destination $component.component
    New-Item -ItemType Directory -Path $module -Force | Out-Null
    Copy-Item -LiteralPath $licenses -Destination $module -Recurse -Force
    Get-ChildItem -LiteralPath $source -File | Where-Object { $_.Name -match '^(LICENSE|LICENCE|COPYING|COPYRIGHT)' } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $module -Force
    }
}
$sbom = Join-Path $kitRoot 'sbom'
if (-not (Test-Path -LiteralPath $sbom -PathType Container)) { throw "Qt component SBOMs are missing: $sbom" }
Copy-Item -LiteralPath $sbom -Destination $destination -Recurse -Force
$patches = Join-Path $destination 'patches'
New-Item -ItemType Directory -Path $patches -Force | Out-Null
foreach ($patch in $qt.local_patches) {
    Copy-Item -LiteralPath (Join-Path $projectRoot $patch) -Destination $patches -Force
}
$qt | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $destination 'sources.json') -Encoding utf8
Write-Output "Prepared Qt component notices: $destination"
