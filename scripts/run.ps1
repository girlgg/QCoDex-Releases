[CmdletBinding(PositionalBinding = $false)]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [Parameter(Position = 0, ValueFromRemainingArguments = $true)]
    [string[]]$AppArguments = @()
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$preset = "windows-$($Configuration.ToLowerInvariant())"
$command = $null
for ($index = 0; $index -lt $AppArguments.Count; ++$index) {
    if ($AppArguments[$index] -eq '--data-root') { ++$index; continue }
    $command = $AppArguments[$index]
    break
}
$interactive = (-not $command -or $command -eq 'ui') -and $AppArguments -notcontains '--offscreen' -and $AppArguments -notcontains '--script'
$executable = if ($interactive) { 'QCoDex.exe' } else { 'QCoDex-Cmd.exe' }
$binary = Join-Path $projectRoot "out/build/$preset/bin/$executable"
if (-not (Test-Path -LiteralPath $binary)) {
    throw "Build $preset first with scripts/build.ps1. Expected $binary"
}

& $binary @AppArguments
exit $LASTEXITCODE
