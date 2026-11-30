param(
    [Parameter(Mandatory = $true)][string]$DistributionMaterialsRoot,
    [string]$QtWebSocketsRuntime,
    [string]$QtWebSocketsVersion
)
$ErrorActionPreference = 'Stop'
foreach ($required in @('source-index.json', 'THIRD-PARTY-NOTICES.txt', 'licenses/third-party')) {
    if (!(Test-Path -LiteralPath (Join-Path $DistributionMaterialsRoot $required))) { throw "Missing distribution materials: $required" }
}
$records = @(Get-Content -LiteralPath (Join-Path $DistributionMaterialsRoot 'source-index.json') -Raw | ConvertFrom-Json)
if ($records.Count -eq 0) { throw 'The source index contains no components' }
$components = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$archivePaths = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($record in $records) {
    $part = [string]$record.sourcePart
    $component = [string]$record.path
    $archive = [string]$record.archive
    if ($component -notmatch '^[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*$' -or
        @($component -split '/' | Where-Object { $_ -eq '.' -or $_ -eq '..' }).Count -gt 0 -or
        [string]::IsNullOrWhiteSpace($archive) -or $archive -match '[/\\]' -or $archive -in @('.', '..') -or
        [string]$record.sha256 -notmatch '^[a-fA-F0-9]{64}$' -or
        $part -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]*\.zip$') {
        throw "Incomplete source index entry: $($record.path)"
    }
    if (!$components.Add([string]$record.path)) { throw "Duplicate source index entry: $($record.path)" }
    $member = 'archives/' + ([string]$record.path).Replace('/', '__') + '/' + [string]$record.archive
    if (!$archivePaths.Add($part + "`0" + $member)) { throw "Duplicate archive path: $member" }
}
if ($QtWebSocketsRuntime -or $QtWebSocketsVersion) {
    if (!$QtWebSocketsVersion -or !$QtWebSocketsRuntime -or !(Test-Path -LiteralPath $QtWebSocketsRuntime -PathType Leaf)) {
        throw 'Qt WebSockets runtime and its version are required'
    }
    $record = $records | Where-Object path -eq 'libs/qt6/qtwebsockets'
    if (!$record) { throw 'Missing Qt WebSockets source index entry (libs/qt6/qtwebsockets)' }
    if ($record.version -ne $QtWebSocketsVersion) {
        throw "Qt WebSockets source version $($record.version) does not match runtime $QtWebSocketsVersion"
    }
    if ((Get-FileHash -LiteralPath $QtWebSocketsRuntime -Algorithm SHA256).Hash -ne $record.runtimeSha256) {
        throw 'Qt WebSockets runtime SHA-256 does not match the source index'
    }
    $notices = Join-Path $DistributionMaterialsRoot 'licenses/third-party/libs__qt6__qtwebsockets'
    foreach ($license in @('GPL-3.0-only.txt', 'LGPL-3.0-only.txt')) {
        $notice = Join-Path $notices $license
        if (!(Test-Path -LiteralPath $notice -PathType Leaf) -or (Get-Item -LiteralPath $notice).Length -eq 0) {
            throw "Missing Qt WebSockets license: $license"
        }
    }
    $partPath = Join-Path $DistributionMaterialsRoot $record.sourcePart
    if (!(Test-Path -LiteralPath $partPath -PathType Leaf)) { throw "Missing Qt WebSockets source part: $($record.sourcePart)" }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead($partPath)
    try {
        $member = 'archives/libs__qt6__qtwebsockets/' + $record.archive
        $entries = @($zip.Entries | Where-Object FullName -ceq $member)
        if ($entries.Count -ne 1 -or $entries[0].Length -le 0) { throw "Expected one Qt WebSockets source archive: $member" }
        $stream = $entries[0].Open()
        try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash } finally { $stream.Dispose() }
        if ($hash -ne $record.sha256) { throw 'Qt WebSockets source archive SHA-256 does not match the source index' }
    } finally { $zip.Dispose() }
}
Write-Output "Source index structure verified: $($records.Count) components"
