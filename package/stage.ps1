# Stage the TwinPort package. It supports VODKA 0.8.1 only: payload\0.8.1 and its versions.json entry.
param(
    [Parameter(Mandatory = $true)][string]$Destination,
    # The official vodka-win64.zip, or an unmodified folder extracted from it.
    [string]$UpstreamZip,
    [string]$UpstreamDir,
    [Parameter(Mandatory = $true)][string]$HostExe,
    [Parameter(Mandatory = $true)][string]$CoreDll,
    [Parameter(Mandatory = $true)][string]$PluginAsi,
    [Parameter(Mandatory = $true)][string]$NativeTable,
    [Parameter(Mandatory = $true)][string]$LauncherExe,
    # TwinPortClient.exe (labs\remote\build.ps1): the Remote client, started with --host by TwinPort.exe.
    # Left out of 0.8.0 (Remote waits for a later version): omit it and no remote folder is shipped.
    [string]$RemoteExe
)
. "$PSScriptRoot\common.ps1"

$VodkaVersion = '0.8.1'
# The official vodka-win64.zip, and its vodka.exe to accept an extracted folder instead.
$UpstreamSha256 = 'E12BD35AA927EF22825E6AE130B85F83DE66BAF06BF6E869C755F0D3662DE040'
$releases = @{ 'F48D913F99A127C7F398F8F8F375A77FC6ED1D9192754C05B188052CDEFDA0A5' = $VodkaVersion }
if (!$UpstreamZip -eq !$UpstreamDir) { throw 'Pass -UpstreamZip or -UpstreamDir.' }
if ($UpstreamZip) { Assert-Digest $UpstreamZip $UpstreamSha256 }
$root = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
$versionsPath = Join-Path $root 'versions.json'
if (Test-Path -LiteralPath $root) { throw "Destination already exists: $root" }
Assert-NormalDirectory (Split-Path -Parent $root)
# Player layout: TwinPort.exe and README.txt on top, the launcher's scripts in app\, binaries in payload\.
foreach ($dir in @('app', 'payload')) { [void][IO.Directory]::CreateDirectory((Join-Path $root $dir)) }
foreach ($file in @('common.ps1', 'launcher.ps1', 'switch-mode.ps1', 'status.ps1', 'play.ps1', 'uninstall.ps1', 'update.ps1')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination (Join-Path $root 'app')
}
Copy-Item -LiteralPath "$PSScriptRoot\runtimes.json" -Destination (Join-Path $root 'payload')
Copy-Item -LiteralPath "$PSScriptRoot\README.txt" -Destination $root
Copy-Item -LiteralPath $LauncherExe -Destination (Join-Path $root 'TwinPort.exe')
$project = Split-Path -Parent $PSScriptRoot
foreach ($file in @('THIRD_PARTY_NOTICES.md', 'licenses', 'lang')) {
    Copy-Item -LiteralPath (Join-Path $project $file) -Destination $root -Recurse
}
Copy-Item -LiteralPath (Join-Path $project 'LICENSE') -Destination (Join-Path $root 'licenses\TwinPort-MIT.txt')
# The Remote client's bundled licenses ship only with the client.
if (!$RemoteExe) { Remove-Item -LiteralPath (Join-Path $root 'licenses\remote') -Recurse }
$payload = Join-Path $root "payload\$VodkaVersion"
[void][IO.Directory]::CreateDirectory($payload)

$files = [ordered]@{
    'vodka-coop.exe' = $HostExe
    'shvi/shvi_core.dll' = $CoreDll
    'shvi/plugins/story_probe.asi' = $PluginAsi
}
if ($RemoteExe) { $files['remote/TwinPortClient.exe'] = $RemoteExe }
# The unmodified NativeDB table of ScriptHook VI (CC BY 4.0, see THIRD_PARTY_NOTICES.md).
Assert-Digest $NativeTable '4CF36D398780C4BC669EB61CEBBCDF2D92EB7C75423119FA1D4561264198F4F7'
$files['shvi/natives/1794606036.json'] = $NativeTable
# SDL_GameControllerDB (zlib), filtered by tools/make-gamecontrollerdb.py: the co-op game's SDL reads it, nothing is downloaded.
$files['gamecontrollerdb.txt'] = "$PSScriptRoot\gamecontrollerdb.txt"
$hashes = [ordered]@{}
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
# The plugin finds the package root by this file: keep it even with one version.
@{ $vodkaHash = $VodkaVersion } | ConvertTo-Json | Set-Content -LiteralPath $versionsPath -Encoding ASCII
# Every shipped file with its SHA-256: app\update.ps1 removes a file a later version no longer ships only while it is
# still this one, so a file the player changed is never deleted. Written last, after every other file.
$inventory = [ordered]@{}
foreach ($file in Get-ChildItem -LiteralPath $root -Recurse -File -Force | Sort-Object { $_.FullName.ToUpperInvariant() }) {
    $inventory[$file.FullName.Substring($root.TrimEnd('\').Length + 1).Replace('\', '/')] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
}
$inventory | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root 'inventory.json') -Encoding ASCII
Write-Output "Staged VODKA $VodkaVersion ($($hashes.Count) verified payload paths) at $root"
