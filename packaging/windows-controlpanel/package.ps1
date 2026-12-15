param(
    [Parameter(Mandatory = $true)][string]$BuildDirectory,
    [Parameter(Mandatory = $true)][string]$DependencyRoot,
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [Parameter(Mandatory = $true)][string]$FFmpegRoot,
    [Parameter(Mandatory = $true)][string]$RuntimeRoot,
    [Parameter(Mandatory = $true)][string]$DistributionMaterialsRoot
)
$ErrorActionPreference = 'Stop'
$sourceRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$webSocketSource = Join-Path $DependencyRoot 'bin/Qt6WebSockets.dll'
$coreSource = Join-Path $DependencyRoot 'bin/Qt6Core.dll'
$ffmpegPluginSource = Join-Path $DependencyRoot 'plugins/multimedia/ffmpegmediaplugin.dll'
foreach ($required in @($webSocketSource, $coreSource, $ffmpegPluginSource)) {
    if (!(Test-Path -LiteralPath $required -PathType Leaf)) { throw "Missing Qt runtime: $required" }
}
$webSocketVersion = [version](Get-Item -LiteralPath $webSocketSource).VersionInfo.ProductVersion
$coreVersion = [version](Get-Item -LiteralPath $coreSource).VersionInfo.ProductVersion
if ($webSocketVersion -ne $coreVersion) { throw "Qt WebSockets $webSocketVersion does not match Qt Core $coreVersion" }
$webSocketHash = (Get-FileHash -LiteralPath $webSocketSource -Algorithm SHA256).Hash
& (Join-Path $PSScriptRoot 'Assert-DistributionMaterials.ps1') -DistributionMaterialsRoot $DistributionMaterialsRoot `
    -QtWebSocketsRuntime $webSocketSource -QtWebSocketsVersion ($webSocketVersion.ToString(3))
$ffmpegVerifier = Join-Path $PSScriptRoot 'verify-ffmpeg.py'
$ffmpegProfile = & python $ffmpegVerifier --list-for-plugin $ffmpegPluginSource --ffmpeg-root $FFmpegRoot
if ($LASTEXITCODE -ne 0) { throw 'Cannot determine the Qt Multimedia FFmpeg ABI and runtime imports' }
$ffmpegInputs = $ffmpegProfile | ConvertFrom-Json
$ffmpegLibraries = @($ffmpegInputs.ffmpeg) + @($ffmpegInputs.appLocalRuntime)
$ffmpegHashes = @{}
foreach ($library in $ffmpegLibraries) {
    $replacement = Join-Path $FFmpegRoot "bin/$library"
    if (!(Test-Path -LiteralPath $replacement -PathType Leaf)) { throw "Missing FFmpeg override: $replacement" }
    $ffmpegHashes[$library] = (Get-FileHash -LiteralPath $replacement -Algorithm SHA256).Hash
}
if ('libvpl.dll' -in $ffmpegInputs.appLocalRuntime) {
    $oneVpl = Get-Item -LiteralPath (Join-Path $FFmpegRoot 'bin/libvpl.dll')
    $versionInfo = $oneVpl.VersionInfo
    $oneVplVersion = '{0}.{1}.{2}' -f $versionInfo.FileMajorPart, $versionInfo.FileMinorPart, $versionInfo.FileBuildPart
    $oneVplRecord = (Get-Content -LiteralPath (Join-Path $DistributionMaterialsRoot 'source-index.json') -Raw |
        ConvertFrom-Json) | Where-Object path -eq 'libs/onevpl'
    if (!$versionInfo.FileVersion -or !$oneVplRecord -or $oneVplRecord.version -ne $oneVplVersion -or
        $oneVplRecord.runtimeSha256 -ne $ffmpegHashes['libvpl.dll']) {
        throw 'The selected oneVPL DLL must match libs/onevpl version and runtimeSha256 in the source index'
    }
}
$packageRoot = [IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $packageRoot) {
    throw "Output must be a new directory, not an existing package: $packageRoot"
}
New-Item -ItemType Directory -Path $packageRoot | Out-Null
function Invoke-Checked([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable exited $LASTEXITCODE" }
}
function Copy-Tree([string]$Source, [string]$Destination, [string[]]$ExcludeNames = @()) {
    if (!(Test-Path -LiteralPath $Source)) { throw "Missing package input: $Source" }
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    Get-ChildItem -LiteralPath $Source -Force | Where-Object Name -NotIn $ExcludeNames |
        Copy-Item -Destination $Destination -Recurse -Force
}
Invoke-Checked 'cmake' @('--install', $BuildDirectory, '--prefix', $packageRoot)
$packageBin = Join-Path $packageRoot 'bin'
$packageQml = Join-Path $packageRoot 'qml'
$packagePlugins = Join-Path $packageRoot 'plugins'
Copy-Tree (Join-Path $packageRoot 'lib/qml') $packageQml
Copy-Tree (Join-Path $packageRoot 'lib/plugins') $packagePlugins
# Framework plugins are loaded dynamically, not through PE imports.
foreach ($pluginType in @('kf6', 'kpeople', 'kiconthemes6', 'iconengines', 'styles')) {
    $pluginSource = Join-Path $DependencyRoot "plugins/$pluginType"
    if (Test-Path -LiteralPath $pluginSource) {
        $pluginDestination = Join-Path $packagePlugins $pluginType
        if ($pluginType -eq 'iconengines') {
            # Qt SDKs can contain both SVG icon engines; never copy the debug one into Release.
            Copy-Tree $pluginSource $pluginDestination -ExcludeNames @('qsvgicond.dll')
        } else {
            Copy-Tree $pluginSource $pluginDestination
        }
    }
}
Copy-Tree (Join-Path $DependencyRoot 'qml/org/kde') (Join-Path $packageQml 'org/kde')
foreach ($dataType in @('kf6', 'mime')) {
    Copy-Tree (Join-Path $DependencyRoot "bin/data/$dataType") (Join-Path $packageBin "data/$dataType")
}
$frameworkChinese = Join-Path $DependencyRoot 'bin/data/locale/zh_CN'
if (Test-Path -LiteralPath $frameworkChinese) {
    Copy-Tree $frameworkChinese (Join-Path $packageBin 'data/locale/zh_CN')
}
foreach ($helper in @('dbus-daemon.exe', 'dbus-send.exe', 'kioworker.exe', 'SnoreToast.exe')) {
    $helperSource = Join-Path $DependencyRoot "bin/$helper"
    if (Test-Path -LiteralPath $helperSource) { Copy-Item -LiteralPath $helperSource -Destination $packageBin }
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'qt.conf') -Destination $packageBin
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'session.conf') -Destination (Join-Path $packageBin 'data/dbus-1/session.conf')
$deployArguments = @('--release', '--compiler-runtime', '--qtpaths', (Join-Path $DependencyRoot 'bin/qtpaths.exe'),
    '--qmldir', (Join-Path $sourceRoot 'app/qml'), '--qmldir', (Join-Path $sourceRoot 'indicator'),
    '--qmldir', (Join-Path $sourceRoot 'smsapp'),
    '--qmlimport', (Join-Path $BuildDirectory 'bin'), '--qmlimport', (Join-Path $DependencyRoot 'qml'),
    '--dir', $packageBin, '--plugindir', $packagePlugins, '--qml-deploy-dir', $packageQml,
    '--translationdir', (Join-Path $packageRoot 'translations'), '--translations', 'en,zh_CN',
    '--skip-plugin-types', 'qmltooling', '--include-plugins', 'qoffscreen', '--openssl-root', $DependencyRoot)
$deployArguments += @(Get-ChildItem -LiteralPath $packageBin -Filter 'kdeconnect*.exe' | ForEach-Object FullName)
Invoke-Checked (Join-Path $DependencyRoot 'bin/windeployqt.exe') $deployArguments
foreach ($platform in @('qwindows.dll', 'qoffscreen.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $packagePlugins "platforms/$platform") -PathType Leaf)) {
        throw "Qt deployment did not stage the required platform plugin: $platform. Check the dependency prefix metadata."
    }
}
$ffmpegPlugin = Join-Path $packagePlugins 'multimedia/ffmpegmediaplugin.dll'
if (!(Test-Path -LiteralPath $ffmpegPlugin -PathType Leaf) -or
    (Get-FileHash -LiteralPath $ffmpegPlugin -Algorithm SHA256).Hash -ne
    (Get-FileHash -LiteralPath $ffmpegPluginSource -Algorithm SHA256).Hash) {
    throw 'Qt deployment did not stage the selected FFmpeg media plugin'
}
foreach ($library in $ffmpegLibraries) {
    $replacement = Join-Path $FFmpegRoot "bin/$library"
    Copy-Item -LiteralPath $replacement -Destination (Join-Path $packageBin $library) -Force
}
$runtimeLibraries = @('concrt140.dll', 'msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll',
    'msvcp140_atomic_wait.dll', 'msvcp140_codecvt_ids.dll', 'vccorlib140.dll',
    'vcruntime140.dll', 'vcruntime140_1.dll', 'vcruntime140_threads.dll', 'vcomp140.dll')
foreach ($library in $runtimeLibraries) {
    $replacement = Join-Path $RuntimeRoot "bin/$library"
    if (!(Test-Path -LiteralPath $replacement -PathType Leaf)) { throw "Missing release CRT: $replacement" }
    Copy-Item -LiteralPath $replacement -Destination (Join-Path $packageBin $library) -Force
}
# windeployqt scans application EXEs, not the control-panel plugin importing this DLL.
$webSocketRuntime = Join-Path $packageBin 'Qt6WebSockets.dll'
if (!(Test-Path -LiteralPath $webSocketRuntime -PathType Leaf)) {
    Copy-Item -LiteralPath $webSocketSource -Destination $webSocketRuntime
}
if ((Get-FileHash -LiteralPath $webSocketRuntime -Algorithm SHA256).Hash -ne $webSocketHash) {
    throw 'Deployed Qt WebSockets runtime does not match the verified copy'
}
Invoke-Checked 'cmake' @("-DPACKAGE_ROOT=$packageRoot", "-DDEPENDENCY_ROOT=$DependencyRoot",
    "-DFFMPEG_OVERRIDE_ROOT=$FFmpegRoot", "-DFFMPEG_OVERRIDE_LIBRARIES=$($ffmpegLibraries -join ';')",
    "-DRUNTIME_OVERRIDE_ROOT=$RuntimeRoot",
    '-P', (Join-Path $PSScriptRoot 'runtime-dependencies.cmake'))
foreach ($library in $ffmpegLibraries) {
    if ((Get-FileHash -LiteralPath (Join-Path $packageBin $library) -Algorithm SHA256).Hash -ne $ffmpegHashes[$library]) {
        throw "Packaged FFmpeg does not match the supplied override: $library"
    }
}
Copy-Tree (Join-Path $sourceRoot 'LICENSES') (Join-Path $packageRoot 'licenses/kdeconnect')
Copy-Tree (Join-Path $DependencyRoot 'licenses') (Join-Path $packageRoot 'licenses/dependencies')
Copy-Tree (Join-Path $DistributionMaterialsRoot 'licenses/third-party') (Join-Path $packageRoot 'licenses/third-party')
Copy-Item -LiteralPath (Join-Path $DistributionMaterialsRoot 'source-index.json'),
    (Join-Path $DistributionMaterialsRoot 'THIRD-PARTY-NOTICES.txt') -Destination $packageRoot
foreach ($launcher in @('Start-ControlPanel.cmd', 'Start-ControlPanel.ps1')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $launcher) -Destination $packageRoot
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.zh-CN.md') -Destination $packageRoot
Invoke-Checked 'python' @($ffmpegVerifier, $packageRoot)
Write-Output "Package staged: $packageRoot"
