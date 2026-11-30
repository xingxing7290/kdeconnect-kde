param([Parameter(Mandatory = $true)][string]$EvidenceDirectory)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $EvidenceDirectory) { throw 'Evidence directory must be new' }
New-Item -ItemType Directory -Path $EvidenceDirectory | Out-Null
$validator = Join-Path $PSScriptRoot 'Assert-DistributionMaterials.ps1'
$valid = @{path = 'libs/example'; archive = 'source.tar.gz'; sha256 = ('a' * 64); sourcePart = 'sources-part-1.zip'}
$missingPart = $valid.Clone(); $missingPart.sourcePart = ''
$traversal = $valid.Clone(); $traversal.sourcePart = '../sources.zip'
$badHash = $valid.Clone(); $badHash.sha256 = 'invalid'
$missingComponent = $valid.Clone(); $missingComponent.path = ''
$traversalComponent = $valid.Clone(); $traversalComponent.path = 'libs/../example'
$traversalArchive = $valid.Clone(); $traversalArchive.archive = '../source.tar.gz'
$backslashArchive = $valid.Clone(); $backslashArchive.archive = 'folder\source.tar.gz'
$cases = @(
    @{name = 'valid'; record = $valid; accepted = $true},
    @{name = 'missing-part'; record = $missingPart; accepted = $false},
    @{name = 'traversal-part'; record = $traversal; accepted = $false},
    @{name = 'bad-hash'; record = $badHash; accepted = $false},
    @{name = 'missing-component'; record = $missingComponent; accepted = $false},
    @{name = 'traversal-component'; record = $traversalComponent; accepted = $false},
    @{name = 'traversal-archive'; record = $traversalArchive; accepted = $false},
    @{name = 'backslash-archive'; record = $backslashArchive; accepted = $false}
)
foreach ($case in $cases) {
    $root = Join-Path $EvidenceDirectory $case.name
    New-Item -ItemType Directory -Path (Join-Path $root 'licenses/third-party') -Force | Out-Null
    Set-Content -LiteralPath (Join-Path $root 'THIRD-PARTY-NOTICES.txt') -Value 'test fixture' -Encoding utf8
    ConvertTo-Json -InputObject @($case.record) | Set-Content -LiteralPath (Join-Path $root 'source-index.json') -Encoding utf8
    $accepted = $true
    try { & $validator -DistributionMaterialsRoot $root | Out-Null } catch { $accepted = $false }
    if ($accepted -ne $case.accepted) { throw "Unexpected result for $($case.name)" }
    Write-Output "PASS: $($case.name)"
}
$duplicateRoot = Join-Path $EvidenceDirectory 'duplicate-component'
New-Item -ItemType Directory -Path (Join-Path $duplicateRoot 'licenses/third-party') -Force | Out-Null
Set-Content -LiteralPath (Join-Path $duplicateRoot 'THIRD-PARTY-NOTICES.txt') -Value 'test fixture' -Encoding utf8
ConvertTo-Json -InputObject @($valid, $valid) | Set-Content -LiteralPath (Join-Path $duplicateRoot 'source-index.json') -Encoding utf8
try {
    & $validator -DistributionMaterialsRoot $duplicateRoot | Out-Null
    throw 'Expected duplicate rejection'
} catch {
    if ($_.Exception.Message -notmatch 'Duplicate source index entry') { throw }
    Write-Output 'PASS: duplicate-component'
}
$collisionRoot = Join-Path $EvidenceDirectory 'duplicate-archive-path'
New-Item -ItemType Directory -Path (Join-Path $collisionRoot 'licenses/third-party') -Force | Out-Null
Set-Content -LiteralPath (Join-Path $collisionRoot 'THIRD-PARTY-NOTICES.txt') -Value 'test fixture' -Encoding utf8
$collision = $valid.Clone(); $collision.path = 'libs__example'
ConvertTo-Json -InputObject @($valid, $collision) | Set-Content -LiteralPath (Join-Path $collisionRoot 'source-index.json') -Encoding utf8
try {
    & $validator -DistributionMaterialsRoot $collisionRoot | Out-Null
    throw 'Expected duplicate archive path rejection'
} catch {
    if ($_.Exception.Message -notmatch 'Duplicate archive path:') { throw }
    Write-Output 'PASS: duplicate-archive-path'
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
function New-WebSocketsFixture([string]$Name, [string]$Defect) {
    $root = Join-Path $EvidenceDirectory $Name
    $notices = Join-Path $root 'licenses/third-party/libs__qt6__qtwebsockets'
    New-Item -ItemType Directory -Path $notices -Force | Out-Null
    Set-Content -LiteralPath (Join-Path $root 'THIRD-PARTY-NOTICES.txt') -Value 'test fixture'
    foreach ($license in @('GPL-3.0-only.txt', 'LGPL-3.0-only.txt')) {
        if ($Defect -ne 'missing-license' -or $license -ne 'LGPL-3.0-only.txt') {
            Set-Content -LiteralPath (Join-Path $notices $license) -Value 'synthetic notice'
        }
    }
    $runtime = Join-Path $root 'Qt6WebSockets.dll'
    $source = Join-Path $root 'archive.tar.xz'
    Set-Content -LiteralPath $runtime -Value 'synthetic runtime bytes'
    Set-Content -LiteralPath $source -Value 'synthetic source bytes'
    $record = @{
        path = 'libs/qt6/qtwebsockets'
        version = $(if ($Defect -eq 'wrong-version') { '6.12.1' } else { '6.12.0' })
        archive = 'archive.tar.xz'
        sha256 = $(if ($Defect -eq 'wrong-source-hash') { 'b' * 64 } else { (Get-FileHash -LiteralPath $source).Hash })
        runtimeSha256 = $(if ($Defect -eq 'wrong-runtime-hash') { 'a' * 64 } else { (Get-FileHash -LiteralPath $runtime).Hash })
        sourcePart = 'sources-part-1.zip'
    }
    $records = if ($Defect -eq 'missing-record') { @($valid) } else { @($valid, $record) }
    ConvertTo-Json -InputObject $records | Set-Content -LiteralPath (Join-Path $root 'source-index.json')
    if ($Defect -ne 'missing-source-part') {
        $zip = [IO.Compression.ZipFile]::Open((Join-Path $root $record.sourcePart), [IO.Compression.ZipArchiveMode]::Create)
        try {
            $member = 'archives/libs__qt6__qtwebsockets/' + $record.archive
            if ($Defect -eq 'missing-member') { $member = 'unrelated.txt' }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $source, $member)
        } finally { $zip.Dispose() }
    }
    return @{ DistributionMaterialsRoot = $root; QtWebSocketsRuntime = $runtime; QtWebSocketsVersion = '6.12.0' }
}

foreach ($case in @(
    @{name = 'valid-websockets'; error = ''},
    @{name = 'missing-record'; error = 'Missing Qt WebSockets source index entry'},
    @{name = 'wrong-version'; error = 'Qt WebSockets source version'},
    @{name = 'wrong-runtime-hash'; error = 'Qt WebSockets runtime SHA-256'},
    @{name = 'missing-license'; error = 'Missing Qt WebSockets license'},
    @{name = 'missing-source-part'; error = 'Missing Qt WebSockets source part'},
    @{name = 'missing-member'; error = 'Expected one Qt WebSockets source archive'},
    @{name = 'wrong-source-hash'; error = 'Qt WebSockets source archive SHA-256'}
)) {
    $params = New-WebSocketsFixture $case.name $case.name
    $failure = ''
    try { & $validator @params | Out-Null } catch { $failure = $_.Exception.Message }
    if (($case.error -and !$failure.StartsWith($case.error)) -or (!$case.error -and $failure)) {
        throw "Unexpected result for $($case.name): $failure"
    }
    Write-Output "PASS: $($case.name)"
}
