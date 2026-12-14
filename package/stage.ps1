# Stage one VODKA version into a package. Run once per supported version with the same Destination:
# the first run creates the package, the next ones add payload\<version> and its versions.json entry.
param(
    [Parameter(Mandatory = $true)][string]$Destination,
    [Parameter(Mandatory = $true)][string]$VodkaVersion,
    # The official vodka-win64.zip, or an unmodified folder extracted from it.
    [string]$UpstreamZip,
    [string]$UpstreamDir,
    [Parameter(Mandatory = $true)][string]$HostExe,
    [Parameter(Mandatory = $true)][string]$CoreDll,
    [Parameter(Mandatory = $true)][string]$PluginAsi,
    [Parameter(Mandatory = $true)][string]$NativeTable,
    [string]$LauncherExe,
    # SHA-256 published with the upstream vodka-win64.zip; known versions need none.
    [string]$UpstreamSha256
)
. "$PSScriptRoot\common.ps1"

$archives = @{
    '0.7.0' = '5B13C9A6B0DF6579185E0D856C015AFACCED2A65D93D4817838BA18F98880A19'
    '0.7.1' = '6A71A72E4FF896DDA4811592E2CF4F1107B3929305F9E206E0D177A18BF158FF'
}
if (!$UpstreamSha256) { $UpstreamSha256 = $archives[$VodkaVersion] }
if (!$UpstreamSha256) { throw "Unknown VODKA version ${VodkaVersion}: pass -UpstreamSha256" }
if ($VodkaVersion -notmatch '^\d+\.\d+\.\d+$') { throw "Invalid version: $VodkaVersion" }
# vodka.exe of each official release, to accept an extracted folder instead of the archive.
$releases = @{
    'F2B06D8BCC588EC130666E1B19244B726EBD2D172A4820AAA7F4288450E1C41D' = '0.7.0'
    'BEEED5C182CEB16B501BD7661A7FD0D35A83AB5BC13F46F888CE18E9DFB32D6F' = '0.7.1'
}
if (!$UpstreamZip -eq !$UpstreamDir) { throw 'Pass -UpstreamZip or -UpstreamDir.' }
if ($UpstreamZip) { Assert-Digest $UpstreamZip $UpstreamSha256 }
$root = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
$versionsPath = Join-Path $root 'versions.json'
if (Test-Path -LiteralPath $root) {
    if (!(Test-Path -LiteralPath $versionsPath -PathType Leaf)) { throw "Not a package staged by this script: $root" }
} else {
    if (!$LauncherExe) { throw 'The first stage of a package needs -LauncherExe.' }
    Assert-NormalDirectory (Split-Path -Parent $root)
    # Player layout: TwinPort.exe and README.txt on top, the launcher's scripts in app\, binaries in payload\.
    foreach ($dir in @('app', 'payload')) { [void][IO.Directory]::CreateDirectory((Join-Path $root $dir)) }
    foreach ($file in @('common.ps1', 'launcher.ps1', 'switch-mode.ps1', 'status.ps1', 'play.ps1', 'uninstall.ps1')) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination (Join-Path $root 'app')
    }
    Copy-Item -LiteralPath "$PSScriptRoot\runtimes.json" -Destination (Join-Path $root 'payload')
    Copy-Item -LiteralPath "$PSScriptRoot\README.txt" -Destination $root
    Copy-Item -LiteralPath $LauncherExe -Destination (Join-Path $root 'TwinPort.exe')
    $project = Split-Path -Parent $PSScriptRoot
    foreach ($file in @('THIRD_PARTY_NOTICES.md', 'licenses')) {
        Copy-Item -LiteralPath (Join-Path $project $file) -Destination $root -Recurse
    }
    Copy-Item -LiteralPath (Join-Path $project 'LICENSE') -Destination (Join-Path $root 'licenses\TwinPort-MIT.txt')
    '{}' | Set-Content -LiteralPath $versionsPath -Encoding ASCII
}
$payload = Join-Path $root "payload\$VodkaVersion"
if (Test-Path -LiteralPath $payload) { throw "Version already staged: $payload" }
[void][IO.Directory]::CreateDirectory($payload)

$files = [ordered]@{
    'vodka-coop.exe' = $HostExe
    'shvi/shvi_core.dll' = $CoreDll
    'shvi/plugins/story_probe.asi' = $PluginAsi
}
$hashes = [ordered]@{}
# Listed in hashes.json but not shipped: app\common.ps1 fetches it from its pinned upstream.
$hashes['shvi/natives/1794606036.json'] = (Get-FileHash -LiteralPath $NativeTable -Algorithm SHA256).Hash
foreach ($file in $files.GetEnumerator()) {
    $target = Join-Path $payload $file.Key
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $target))
    Copy-Item -LiteralPath $file.Value -Destination $target
    $hashes[$file.Key] = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
}
Copy-Item -LiteralPath "$PSScriptRoot\game-build.json" -Destination $payload

if ($UpstreamDir) {
    $upstream = (Resolve-Path -LiteralPath $UpstreamDir).ProviderPath
    $vodkaHash = (Get-FileHash -LiteralPath (Join-Path $upstream 'vodka.exe') -Algorithm SHA256).Hash
    if ($releases[$vodkaHash] -ne $VodkaVersion) { throw "Not an official VODKA $VodkaVersion folder: $upstream" }
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $upstream 'shader-replace') -Recurse -File) {
        $name = 'shader-replace/' + $file.FullName.Substring($upstream.Length + 16).Replace('\', '/')
        $hashes[$name] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    }
} else {
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $UpstreamZip).ProviderPath)
try {
    $vodka = $zip.GetEntry('vodka.exe')
    if (!$vodka) { throw 'The VODKA archive has no vodka.exe.' }
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = $vodka.Open()
    try { $vodkaHash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
    finally { $stream.Dispose(); $sha.Dispose() }
    foreach ($entry in $zip.Entries) {
        if ($entry.FullName -notmatch '^shader-replace/(?:[A-Za-z0-9_.-]+/)*[A-Za-z0-9_.-]+$' -or
            $entry.FullName -match '(?:^|/)\.\.?(/|$)') { continue }
        # Hash only: the user's own VODKA folder has the same files and app\common.ps1 copies them.
        $sha = [Security.Cryptography.SHA256]::Create()
        $stream = $entry.Open()
        try { $hashes[$entry.FullName] = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $stream.Dispose(); $sha.Dispose() }
    }
} finally { $zip.Dispose() }
}
if ($hashes.Count -eq $files.Count + 1) { throw 'Verified VODKA archive did not contain shader replacements.' }
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$payload\hashes.json" -Encoding ASCII
$known = [ordered]@{}
(Get-Content -Raw -LiteralPath $versionsPath | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $known[$_.Name] = $_.Value }
$known[$vodkaHash] = $VodkaVersion
$known | ConvertTo-Json | Set-Content -LiteralPath $versionsPath -Encoding ASCII
Write-Output "Staged VODKA $VodkaVersion ($($hashes.Count) verified payload paths) at $root"
