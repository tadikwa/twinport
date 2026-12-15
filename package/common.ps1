$ErrorActionPreference = 'Stop'
$Version = '0.6.0'
$ProfileVersion = '0.1.0'
$Marker = '.vodka-local-coop'
$LocalSettings = 'local-settings.json'

function Read-FolderPath($Label, $Default = '') {
    $prompt = if ($Default) { "$Label [$Default]" } else { $Label }
    $entered = (Read-Host $prompt).Trim().Trim('"')
    if ($entered) { return $entered }
    if ($Default) { return $Default }
    throw "A directory is required: $Label"
}

function Find-ConfiguredGame {
    $launcherConfig = Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json'
    if (!(Test-Path -LiteralPath $launcherConfig -PathType Leaf)) { return }
    try { $savedGame = (Get-Content -Raw -LiteralPath $launcherConfig | ConvertFrom-Json).paths.gameDir }
    catch { return }
    if ($savedGame -and (Test-Path -LiteralPath (Join-Path $savedGame 'game_scarlett_master.exe') -PathType Leaf)) {
        return $savedGame
    }
}

# The payload is payload\<version>, chosen from the SHA-256 of the reference vodka.exe listed in
# versions.json. This TwinPort lists VODKA 0.7.5 only.
function Get-CoopPayload($Target, $Reference) {
    $version = Get-VodkaVersion $Target $Reference
    if (!$version) { throw "This TwinPort needs VODKA 0.7.5. Update VODKA, then click Play again. Folder: $Reference" }
    Join-Path (Join-Path $Target 'payload') $version
}

function Get-VodkaVersion($Target, $Reference) {
    $hash = (Get-FileHash -LiteralPath (Join-Path $Reference 'vodka.exe') -Algorithm SHA256).Hash
    (Get-Content -Raw -LiteralPath (Join-Path $Target 'versions.json') | ConvertFrom-Json).$hash
}

# Files the package does not ship, taken once and checked against hashes.json: the NativeDB
# table (a ScriptHook VI file, see THIRD_PARTY_NOTICES.md), the shader replacements from the
# user's own VODKA.
# shortcut: the NativeDB table is imported from a local copy only (its upstream repository is
# offline and its redistribution is not settled), ship it or add a source once that is settled.
function Find-NativeTable($Payload, $Hash) {
    $payloads = Split-Path -Parent $Payload
    $root = Split-Path -Parent $payloads
    # A table kept by an earlier TwinPort payload, then any .json file put in TwinPort\natives.
    $folders = @(Get-ChildItem -LiteralPath $payloads -Directory | ForEach-Object { Join-Path $_.FullName 'shvi\natives' }) +
        @(Join-Path $root 'natives')
    $candidates = $folders | Where-Object { Test-Path -LiteralPath $_ -PathType Container } |
        ForEach-Object { Get-ChildItem -LiteralPath $_ -Filter '*.json' -File }
    foreach ($candidate in $candidates) {
        if ((Get-FileHash -LiteralPath $candidate.FullName -Algorithm SHA256).Hash -eq $Hash) { return $candidate.FullName }
    }
}
function Complete-CoopPayload($Payload, $Reference, $Hashes) {
    foreach ($file in $Hashes.PSObject.Properties) {
        $path = Join-Path $Payload $file.Name
        if (Test-Path -LiteralPath $path -PathType Leaf) { continue }
        $part = "$path.part"
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
        if ($file.Name -like 'shvi/natives/*') {
            $source = Find-NativeTable $Payload $file.Value
            if (!$source) {
                $folder = Join-Path (Split-Path -Parent (Split-Path -Parent $Payload)) 'natives'
                throw "TwinPort needs the ScriptHook VI NativeDB table for game build 1794606036 (native_table_full.json, SHA-256 $($file.Value)). Put that file in $folder, then click Play again. See README.txt."
            }
            Write-Output "Using the ScriptHook VI native table: $source"
            Copy-Item -LiteralPath $source -Destination $part
        } elseif ($file.Name -like 'shader-replace/*' -and $Reference) {
            # An older VODKA updater can leave out shader binding files (.cbvs, .srvs, .tsrvs, .tuavs).
            if (!(Test-Path -LiteralPath (Join-Path $Reference $file.Name) -PathType Leaf)) {
                throw "Your VODKA folder is missing $($file.Name). Run VODKA-Setup.exe or extract the full official vodka-win64.zip 0.7.5 into your VODKA folder (saves and settings are kept), then click Play again."
            }
            Copy-Item -LiteralPath (Join-Path $Reference $file.Name) -Destination $part
        } else { continue }
        if ((Get-FileHash -LiteralPath $part -Algorithm SHA256).Hash -ne $file.Value) {
            Remove-Item -LiteralPath $part -Force
            throw "Unexpected content, not used: $($file.Name)"
        }
        Move-Item -LiteralPath $part -Destination $path
    }
}

function Assert-Digest($Path, $Hash) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf) -or
        (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Hash) {
        throw "Missing or incompatible file: $Path"
    }
}

function Copy-GraphicsRuntime($Source, $Target, $Runtime) {
    foreach ($file in $Runtime.PSObject.Properties) {
        Assert-Digest (Join-Path $Source $file.Name) $file.Value
    }
    if ($Source -eq $Target) { return }
    foreach ($file in $Runtime.PSObject.Properties) {
        $path = Join-Path $Target $file.Name
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
        Assert-NormalDirectory (Split-Path -Parent $path)
        if (Test-Path -LiteralPath $path) {
            if ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "A graphics runtime file is redirected: $path"
            }
        }
        Copy-Item -LiteralPath (Join-Path $Source $file.Name) -Destination $path
        Assert-Digest $path $file.Value
    }
}

function Assert-NormalDirectory($Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Container)) {
        throw "Directory does not exist: $Path"
    }
    for ($dir = Get-Item -LiteralPath $Path -Force; $null -ne $dir; $dir = $dir.Parent) {
        if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "A directory is redirected by a reparse point: $($dir.FullName)"
        }
    }
}

function Assert-SeparateGameFolder($Target, $Game) {
    if ($Game.StartsWith($Target + '\', [StringComparison]::OrdinalIgnoreCase) -or
        $Target.StartsWith($Game.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -or
        $Game.TrimEnd('\') -eq $Target) {
        throw 'The game and the co-op runtime must be in separate directories.'
    }
}

function Invoke-WithInstallLock($Path, [scriptblock]$Action) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $id = [BitConverter]::ToString($sha.ComputeHash(
            [Text.Encoding]::Unicode.GetBytes($Path.ToUpperInvariant()))).Replace('-', '')
    } finally { $sha.Dispose() }
    $mutex = New-Object Threading.Mutex($false, "Local\VodkaCoop-$id")
    $locked = $false
    try {
        try { $locked = $mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
        if (!$locked) { throw 'Close the session using this installation and try again.' }
        & $Action
    } finally {
        if ($locked) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
}
