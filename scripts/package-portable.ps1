[CmdletBinding()]
param(
    [string]$BuildDirectory = 'out/build/windows-release',
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = [IO.Path]::GetFullPath($BuildDirectory, $project)
$bin = Join-Path $build 'bin'
$tools = Join-Path $build 'portable-tools'
$version = (Get-Item -LiteralPath (Join-Path $bin 'QCoDex.exe')).VersionInfo.ProductVersion
if ($version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$' -or
    (Get-Item -LiteralPath (Join-Path $bin 'QCoDex-Cmd.exe')).VersionInfo.ProductVersion -ne $version) {
    throw 'Build the matching GUI and Console Release binaries first.'
}
if (-not $OutputDirectory) { $OutputDirectory = "out/releases/$version" }
$output = [IO.Path]::GetFullPath($OutputDirectory, $project)
New-Item -ItemType Directory -Path $output -Force | Out-Null

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or -not $vs) { throw 'The Visual Studio x64 redistributable could not be located.' }
$redist = Get-ChildItem -Path (Join-Path $vs 'VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT') -Directory |
    Sort-Object { [version]$_.Parent.Parent.Name } -Descending | Select-Object -First 1
if (-not $redist) { throw 'The Visual Studio x64 redistributable could not be located.' }
$crt = Get-ChildItem -LiteralPath $redist.FullName -File -Filter '*.dll'
if (-not ($crt.Name -contains 'vcruntime140.dll')) { throw 'The x64 runtime is incomplete.' }

$payload = [Collections.Generic.SortedDictionary[string,string]]::new([StringComparer]::Ordinal)
foreach ($name in @('QCoDex.exe', 'QCoDex-Cmd.exe')) {
    $payload.Add($name, (Get-Item -LiteralPath (Join-Path $bin $name)).FullName)
}
$payload.Add('QCoDex-Updater.exe', (Get-Item -LiteralPath (Join-Path $tools 'QCoDex-Updater.exe')).FullName)
$payload.Add('layout-package.ps1', (Get-Item -LiteralPath (Join-Path $PSScriptRoot 'layout-package.ps1')).FullName)
foreach ($file in (Get-ChildItem -LiteralPath $bin -File -Filter '*.dll')) {
    if ($file.Name -notlike 'Qt6*.dll' -and $file.Name -ne 'dxil.dll' -and $crt.Name -notcontains $file.Name) {
        $payload.Add($file.Name, $file.FullName)
    }
}
foreach ($file in $crt) { $payload.Add($file.Name, $file.FullName) }
$languageResources = Join-Path $project 'app/resources/i18n/languages'
foreach ($file in (Get-ChildItem -LiteralPath $languageResources -Recurse -File -Filter '*.json')) {
    $relative = [IO.Path]::GetRelativePath($languageResources, $file.FullName).Replace('\', '/')
    $payload.Add("languages/$relative", $file.FullName)
}
foreach ($directory in @('asset-layouts', 'diagnostics', 'licenses', 'python')) {
    $path = Join-Path $bin $directory
    foreach ($file in (Get-ChildItem -LiteralPath $path -Recurse -File)) {
        if ($file.Extension -notin @('.pdb', '.lib', '.exp', '.ilk', '.pyc')) {
            $relative = [IO.Path]::GetRelativePath($bin, $file.FullName).Replace('\', '/')
            if ($relative -notlike 'licenses/qt/*') { $payload.Add($relative, $file.FullName) }
        }
    }
}

function Write-ZipText($zip, [string]$name, [string]$value) {
    $entry = $zip.CreateEntry($name)
    $writer = [IO.StreamWriter]::new($entry.Open(), [Text.UTF8Encoding]::new($false))
    try { $writer.Write($value) } finally { $writer.Dispose() }
}

$archive = Join-Path $output "QCoDex-$version-windows-x64.zip"
$temporary = "$archive.$([Guid]::NewGuid().ToString('N')).partial"
try {
    $zip = [IO.Compression.ZipFile]::Open($temporary, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($name in @('QCoDex.exe', 'QCoDex-Cmd.exe')) {
            $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $tools $name), $name)
        }
        foreach ($file in $crt) {
            $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $file.Name)
        }
        Write-ZipText $zip 'active-version' "$version`n"
        $files = [ordered]@{}
        foreach ($file in $payload.GetEnumerator()) {
            $files[$file.Key] = (Get-FileHash -LiteralPath $file.Value -Algorithm SHA256).Hash.ToLowerInvariant()
            $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.Value,
                "versions/$version/$($file.Key)", [IO.Compression.CompressionLevel]::Optimal)
        }
        $manifest = @{ format = 1; version = $version; files = $files } | ConvertTo-Json -Compress -Depth 4
        Write-ZipText $zip "versions/$version/package-manifest.json" $manifest
    }
    finally { $zip.Dispose() }
    [IO.File]::Move($temporary, $archive, $true)
    Get-FileHash -LiteralPath $archive -Algorithm SHA256
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
}
