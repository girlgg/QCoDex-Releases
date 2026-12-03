[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('prepare-qt','prepare-linguist')][string]$Task,
    [Parameter(Mandatory)][string]$BuildDirectory
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$taskRoot = [IO.Path]::GetFullPath((Join-Path $projectRoot ".local/tasks/$Task"))
if (-not (Test-Path -LiteralPath $BuildDirectory)) {
    return
}

# 只清理本次依赖准备的工作目录，不接收 SDK、产品输出或任意 out 路径。
$buildItem = Get-Item -LiteralPath $BuildDirectory -Force
$resolvedBuild = (Resolve-Path -LiteralPath $BuildDirectory).Path
if (($buildItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    -not $buildItem.PSIsContainer -or
    ($resolvedBuild -ne $taskRoot -and
        -not $resolvedBuild.StartsWith($taskRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase))) {
    throw "Refusing to clean a path outside the dependency task: $resolvedBuild"
}

try {
    Remove-Item -LiteralPath $resolvedBuild -Recurse -Force -ErrorAction Stop
    Write-Output "Removed dependency build directory: $resolvedBuild"
} catch {
    # 已成功安装的可重建内容无法删除时，保留相对路径移入待删目录。
    $holdingRoot = Join-Path $projectRoot ".local/tasks/deferred-cleanup/$Task/$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))"
    $relativePath = [IO.Path]::GetRelativePath($projectRoot, $resolvedBuild)
    $holdingPath = [IO.Path]::GetFullPath((Join-Path $holdingRoot $relativePath))
    if (-not $holdingPath.StartsWith([IO.Path]::GetFullPath($holdingRoot) + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to move a dependency build outside its holding directory: $holdingPath"
    }
    try {
        New-Item -ItemType Directory -Path (Split-Path -Parent $holdingPath) -Force | Out-Null
        Move-Item -LiteralPath $resolvedBuild -Destination $holdingPath -ErrorAction Stop
        [ordered]@{ source=$resolvedBuild; destination=$holdingPath; reason='dependency build cleanup failed' } |
            ConvertTo-Json | Set-Content -LiteralPath (Join-Path $holdingRoot 'move.json') -Encoding utf8
        Write-Warning "Dependency build moved for later deletion: $holdingPath"
    } catch {
        Write-Warning "Dependency build cleanup incomplete; retained at $resolvedBuild or $holdingPath. $($_.Exception.Message)"
    }
}
