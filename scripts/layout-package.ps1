[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Pack', 'Check', 'Install', 'Rollback')]
    [string]$Action,
    [string]$Package,
    [string]$Config,
    [string]$Console,
    [string]$Layouts,
    [switch]$KeepActive
)

$ErrorActionPreference = 'Stop'
$siblingConsole = Join-Path $PSScriptRoot 'QCoDex-Cmd.exe'
$project = if ([IO.File]::Exists($siblingConsole)) { $PSScriptRoot } else { Split-Path -Parent $PSScriptRoot }
if (-not $Console) {
    $Console = if ([IO.File]::Exists($siblingConsole)) { $siblingConsole } else { 'out/build/windows-release/bin/QCoDex-Cmd.exe' }
}
$consolePath = [IO.Path]::GetFullPath($Console, $project)
$utf8 = [Text.UTF8Encoding]::new($false)
$digestPattern = '^[a-f0-9]{64}$'
$filenamePattern = '^ff(24|25)-[a-z0-9_-]+\.toml$'
$manifestName = 'manifest.json'

function Confirm-LayoutPackage([string]$directory) {
    $report = & $consolePath layout-package-check --directory $directory
    if ($LASTEXITCODE -ne 0) {
        throw "The product rejected the FastFile layout release."
    }
    $verified = $report | ConvertFrom-Json
    if ($verified.schema -cne 'qcodex.fastfile-layout-check/1' -or
        $verified.manifest_sha256 -cnotmatch $digestPattern) {
        throw "The product returned an invalid layout verification receipt."
    }
    return $verified.manifest_sha256
}

function Expand-LayoutPackage([string]$archivePath, [string]$staging) {
    $archive = [IO.Compression.ZipFile]::OpenRead($archivePath)
    try {
        if ($archive.Entries.Count -lt 2 -or $archive.Entries.Count -gt 513) {
            throw "Unexpected number of entries in the FastFile layout archive."
        }
        $layoutDirectory = Join-Path $staging 'asset-layouts'
        [void][IO.Directory]::CreateDirectory($layoutDirectory)
        $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($entry in $archive.Entries) {
            $entryName = $entry.FullName
            if (-not $seen.Add($entryName)) {
                throw "Duplicate layout entry '$entryName'."
            }
            if ($entryName -ceq $manifestName -and $entry.Length -le 64KB) {
                $destination = Join-Path $staging $manifestName
            } elseif ($entryName.StartsWith('asset-layouts/', [StringComparison]::Ordinal) -and
                $entry.Name -cmatch $filenamePattern -and $entryName -ceq "asset-layouts/$($entry.Name)" -and
                $entry.Length -le 1MB) {
                $destination = Join-Path $layoutDirectory $entry.Name
            } else {
                throw "Unrecognized or oversized layout entry '$entryName'."
            }
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $destination, $false)
        }
    } finally {
        $archive.Dispose()
    }
}

function Read-Activation([string]$state) {
    if (-not [IO.File]::Exists($state)) {
        return @{ schema_version = 1; current = ''; previous = '' }
    }
    $activation = Get-Content -LiteralPath $state -Raw | ConvertFrom-Json -AsHashtable
    if ($activation.schema_version -ne 1 -or $activation.current -isnot [string] -or
        $activation.previous -isnot [string] -or
        ($activation.current -and $activation.current -cnotmatch $digestPattern) -or
        ($activation.previous -and $activation.previous -cnotmatch $digestPattern)) {
        throw "Invalid FastFile layout activation record."
    }
    return $activation
}

function Set-Activation([string]$state, [string]$current, [string]$previous) {
    $value = [ordered]@{ schema_version = 1; current = $current; previous = $previous }
    $temporary = "$state.$([Guid]::NewGuid().ToString('N')).partial"
    try {
        $encoded = $utf8.GetBytes(($value | ConvertTo-Json -Compress) + "`n")
        $file = [IO.File]::Open($temporary, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try {
            $file.Write($encoded)
            $file.Flush($true)
        } finally {
            $file.Dispose()
        }
        [IO.File]::Move($temporary, $state, $true)
        return $value
    } finally {
        if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}

if ($Action -in @('Install', 'Rollback')) {
    if (-not $Config) { throw 'Specify the application configuration directory with -Config.' }
    $store = Join-Path ([IO.Path]::GetFullPath($Config, $project)) 'asset-layout-packs'
    [void][IO.Directory]::CreateDirectory($store)
    $state = Join-Path $store 'active.json'
    $lockPath = Join-Path $store 'activation.lock'
}

if ($Action -eq 'Rollback') {
    $lock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    try {
        $activation = Read-Activation $state
        if (-not ($activation.current -or $activation.previous)) {
            throw 'There is no installed FastFile layout release to roll back.'
        }
        if ($activation.previous -and (Confirm-LayoutPackage (Join-Path $store $activation.previous)) -cne $activation.previous) {
            throw 'The previous layout package differs from its activation record.'
        }
        Set-Activation $state $activation.previous $activation.current | ConvertTo-Json -Compress
    } finally {
        $lock.Dispose()
    }
    return
}

if (-not $Package) { throw 'Specify the FastFile layout ZIP with -Package.' }
$archivePath = [IO.Path]::GetFullPath($Package, $project)
$stagingParent = if ($Action -eq 'Install') { $store } else { [IO.Path]::GetTempPath() }
$stagingParent = [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath($stagingParent))
$staging = Join-Path $stagingParent ('.layout-stage-' + [Guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($staging)
try {
    if ($Action -eq 'Pack') {
        if (-not $Layouts) { $Layouts = Join-Path ([IO.Path]::GetDirectoryName($consolePath)) 'asset-layouts' }
        $layoutRoot = [IO.Path]::GetFullPath($Layouts, $project)
        $layoutDirectory = Join-Path $staging 'asset-layouts'
        [void][IO.Directory]::CreateDirectory($layoutDirectory)
        $files = [ordered]@{}
        foreach ($file in (Get-ChildItem -LiteralPath $layoutRoot -File -Filter '*.toml' | Sort-Object Name)) {
            if ($file.Name -cnotmatch $filenamePattern) { throw "Unrecognized layout declaration '$($file.Name)'." }
            $destination = Join-Path $layoutDirectory $file.Name
            [IO.File]::Copy($file.FullName, $destination)
            $files[$file.Name] = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        $manifest = [ordered]@{ schema_version = 1; files = $files } | ConvertTo-Json -Depth 3 -Compress
        [IO.File]::WriteAllText((Join-Path $staging $manifestName), "$manifest`n", $utf8)
        $digest = Confirm-LayoutPackage $staging
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($archivePath))
        $temporary = "$archivePath.$([Guid]::NewGuid().ToString('N')).partial"
        try {
            $archive = [IO.Compression.ZipFile]::Open($temporary, [IO.Compression.ZipArchiveMode]::Create)
            try {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                    $archive, (Join-Path $staging $manifestName), $manifestName)
                foreach ($name in $files.Keys) {
                    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                        $archive, (Join-Path $layoutDirectory $name), "asset-layouts/$name")
                }
            } finally {
                $archive.Dispose()
            }
            [IO.File]::Move($temporary, $archivePath, $true)
        } finally {
            if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
        }
        @{ manifest_sha256 = $digest; package = $archivePath } | ConvertTo-Json -Compress
        return
    }

    Expand-LayoutPackage $archivePath $staging
    $digest = Confirm-LayoutPackage $staging
    if ($Action -eq 'Check') {
        @{ manifest_sha256 = $digest } | ConvertTo-Json -Compress
        return
    }

    $lock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    try {
        $activation = Read-Activation $state
        $installed = Join-Path $store $digest
        if ([IO.Directory]::Exists($installed)) {
            if ((Confirm-LayoutPackage $installed) -cne $digest) {
                throw 'An installed layout release differs from the incoming verified package.'
            }
        } else {
            [IO.Directory]::Move($staging, $installed)
        }
        if ($KeepActive) {
            @{ manifest_sha256 = $digest; directory = $installed } | ConvertTo-Json -Compress
            return
        }
        if ($activation.current -cne $digest) {
            $activation = Set-Activation $state $digest $activation.current
        }
        $activation | ConvertTo-Json -Compress
    } finally {
        $lock.Dispose()
    }
} finally {
    if ([IO.Directory]::Exists($staging) -and
        [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($staging)) -eq $stagingParent -and
        [IO.Path]::GetFileName($staging).StartsWith('.layout-stage-', [StringComparison]::Ordinal)) {
        Remove-Item -LiteralPath $staging -Recurse
    }
}
