# TwinPort updates, from the official GitHub releases only (GitHub is TwinPort's only distribution channel).
#   -Check     prints update=<version> (none, or unknown when offline) and previous=<version>; one request a day at most
#   -Install   downloads the latest release, checks its size and SHA-256 against what GitHub gives, extracts it under
#              updates\ refusing any unsafe path, verifies it, then replaces the package files in one transaction
#   -Rollback  puts back the version the last update replaced
#   -Recover   undoes a transaction that a crash or a power cut interrupted (TwinPort.exe runs it at start)
# Only the package's own files are written. The user's settings (language, mode, controllers, Remote, VODKA
# folder, external mods choice) are never in an accepted package, and their hashes are compared before and after.
# -Api (a URL or a JSON file) and -Mirror (a folder holding the release ZIP) let tools/test-update.ps1 run offline:
# the URL, size and SHA-256 checks stay the same.
param([switch]$Check, [switch]$Install, [switch]$Rollback, [switch]$Recover, [switch]$Force, [string]$Current = '',
      [string]$Api = 'https://api.github.com/repos/tadikwa/twinport/releases/latest', [string]$Mirror)
. "$PSScriptRoot\common.ps1"

$target = (Resolve-Path -LiteralPath "$PSScriptRoot\..").ProviderPath
$updates = Join-Path $target 'updates'
$journal = Join-Path $updates 'transaction.json'
$lastFile = Join-Path $updates 'last.json'
$DownloadPrefix = 'https://github.com/tadikwa/twinport/releases/download/'
$MaxZip = 512MB
$MaxFiles = 4000
# The only paths a TwinPort ZIP may hold: anything else (user settings, absolute paths, .., drive letters, ADS
# colons, backslashes, hidden names) refuses the whole package.
$Segment = '[A-Za-z0-9_+-](?:[A-Za-z0-9_.+-]*[A-Za-z0-9_+-])?'  # no leading or trailing dot (., .., "name.")
$Allowed = "^TwinPort/(?:TwinPort\.exe|README\.txt|THIRD_PARTY_NOTICES\.md|versions\.json|app/[A-Za-z0-9_-]+\.ps1|" +
           "lang/[A-Za-z0-9_-]+\.ini|licenses/(?:$Segment/)*$Segment|payload/runtimes\.json|" +
           "payload/\d+\.\d+\.\d+/(?:$Segment/)*$Segment)$"
# Inside the payload: what the player chose and what play.ps1 copies from their own VODKA.
# Windows device names (CON, NUL, COM1...) are refused anywhere.
$Denied = '(?i)^TwinPort/payload/[^/]+/(?:coop-external-mods\.txt$|shader-replace/|.*\.log$)|/(?:con|prn|aux|nul|com\d|lpt\d)(?:\.[^/]*)?(?:/|$)'

# "1.0.0-beta2" < "1.0.0"; numbers inside the pre-release compare as numbers. $null when not a version.
function Get-VersionKey($Version) {
    if ("$Version" -notmatch '^v?(\d{1,6})\.(\d{1,6})\.(\d{1,6})(?:-([0-9A-Za-z.-]{1,40}))?$') { return $null }
    $pre = if ($Matches[4]) { '0' + [regex]::Replace($Matches[4], '\d+', { param($m) $m.Value.PadLeft(8, '0') }) } else { '1' }
    '{0:D6}.{1:D6}.{2:D6}.{3}' -f [int]$Matches[1], [int]$Matches[2], [int]$Matches[3], $pre
}
function Test-Newer($Candidate, $Installed) {
    $a = Get-VersionKey $Candidate; $b = Get-VersionKey $Installed
    $a -and $b -and [string]::CompareOrdinal($a, $b) -gt 0
}
function Write-Atomic($Path, $Text) {
    $tmp = "$Path.tmp"
    [IO.File]::WriteAllText($tmp, $Text)
    if (Test-Path -LiteralPath $Path) { [IO.File]::Replace($tmp, $Path, [NullString]::Value) } else { [IO.File]::Move($tmp, $Path) }
}
function New-Folder($Path) { [void][IO.Directory]::CreateDirectory($Path); $Path }
function Get-Sha256($Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }
# A file in use (the running TwinPort.exe) can be renamed, not deleted: removed files go to updates\trash first.
function Remove-Aside($Path) {
    if (!(Test-Path -LiteralPath $Path)) { return }
    $trash = New-Folder (Join-Path $updates 'trash')
    $aside = Join-Path $trash ([guid]::NewGuid().ToString('N') + '-' + (Split-Path -Leaf $Path))
    Move-Item -LiteralPath $Path -Destination $aside
    Remove-Item -LiteralPath $aside -Recurse -Force -ErrorAction SilentlyContinue
}
function Clear-Trash { Remove-Item -LiteralPath (Join-Path $updates 'trash') -Recurse -Force -ErrorAction SilentlyContinue }

function Get-Release {
    if (Test-Path -LiteralPath $Api -PathType Leaf) { $json = Get-Content -Raw -LiteralPath $Api }
    else {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $json = (Invoke-WebRequest -UseBasicParsing -Uri $Api -TimeoutSec 20 -Headers @{ 'User-Agent' = 'TwinPort'; Accept = 'application/vnd.github+json' }).Content
    }
    $release = $json | ConvertFrom-Json
    if ($release.draft -or $release.prerelease) { throw 'The latest release is not a public release.' }
    $tag = "$($release.tag_name)"
    if (!(Get-VersionKey $tag)) { throw "Unexpected release tag: $tag" }
    $version = $tag -replace '^v', ''
    $name = "TwinPort-$version-win64.zip"
    $asset = @($release.assets | Where-Object { $_.name -eq $name })
    if ($asset.Count -ne 1) { throw "The release $tag has no $name." }
    $asset = $asset[0]
    if ("$($asset.browser_download_url)" -cne "$DownloadPrefix$tag/$name") { throw 'The download is not a TwinPort GitHub release file: not used.' }
    if ("$($asset.digest)" -notmatch '^sha256:([0-9a-fA-F]{64})$') { throw 'GitHub gives no SHA-256 for this release: not used.' }
    $sha = $Matches[1].ToUpperInvariant()
    $size = [long]$asset.size
    if ($size -le 0 -or $size -gt $MaxZip) { throw "Unexpected size for $name." }
    [pscustomobject]@{ Version = $version; Tag = $tag; Name = $name; Url = "$($asset.browser_download_url)"; Sha256 = $sha; Size = $size }
}

function Assert-Closed {
    $running = @(Get-Process -Name 'vodka-coop', 'vodka', 'vodka-launcher', 'TwinPortClient' -ErrorAction SilentlyContinue)
    if ($running) { throw "Close $(($running.ProcessName | Sort-Object -Unique) -join ', ') before changing TwinPort's version." }
}

# Extracts the TwinPort/ folder of the ZIP into $To; returns the package-relative paths (with \).
function Expand-Package($Zip, $To) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $To) { Remove-Item -LiteralPath $To -Recurse -Force }
    $root = [IO.Path]::GetFullPath((New-Folder $To)).TrimEnd('\') + '\'
    $seen = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    $files = New-Object Collections.Generic.List[string]
    $archive = [IO.Compression.ZipFile]::OpenRead($Zip)
    try {
        if ($archive.Entries.Count -gt $MaxFiles) { throw 'Too many files in the update.' }
        [long]$total = 0
        foreach ($entry in $archive.Entries) {
            $name = $entry.FullName
            if ($name.EndsWith('/')) {  # a folder: only under TwinPort/, created with its files
                if ($name -notmatch "^TwinPort/(?:$Segment/)*$") { throw "Unsafe path in the update: $name" }
                continue
            }
            if ($name -cnotmatch $Allowed -or $name -match $Denied) { throw "Unexpected path in the update: $name" }
            if (!$seen.Add($name)) { throw "Path twice in the update: $name" }
            $total += $entry.Length
            if ($total -gt 2GB) { throw 'The update is too large once extracted.' }
            $relative = $name.Substring(9).Replace('/', '\')
            $path = [IO.Path]::GetFullPath((Join-Path $root $relative))
            if (!$path.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe path in the update: $name" }
            [void](New-Folder (Split-Path -Parent $path))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $path)
            $files.Add($relative)
        }
    } finally { $archive.Dispose() }
    , $files.ToArray()
}

# The package must be complete and its payload must match its own hashes.json (as tools/check-package.py checks).
function Assert-Package($Dir, $Files) {
    foreach ($needed in 'TwinPort.exe', 'versions.json', 'app\common.ps1', 'app\status.ps1', 'app\switch-mode.ps1', 'app\update.ps1') {
        if ($Files -notcontains $needed) { throw "The update has no $needed." }
    }
    $manifests = @($Files | Where-Object { $_ -match '^payload\\[^\\]+\\hashes\.json$' })
    if (!$manifests) { throw 'The update has no payload hashes.json.' }
    foreach ($manifest in $manifests) {
        $prefix = $manifest.Substring(0, $manifest.Length - 'hashes.json'.Length)
        $hashes = Get-Content -Raw -LiteralPath (Join-Path $Dir $manifest) | ConvertFrom-Json
        $listed = @{}
        foreach ($file in $hashes.PSObject.Properties) {
            $listed[$file.Name.Replace('/', '\')] = $true
            if ($file.Name -like 'shader-replace/*') { continue }  # copied from the player's VODKA by play.ps1
            $path = Join-Path $Dir ($prefix + $file.Name.Replace('/', '\'))
            if (!(Test-Path -LiteralPath $path -PathType Leaf) -or (Get-Sha256 $path) -ne "$($file.Value)".ToUpperInvariant()) {
                throw "The update's $prefix$($file.Name) does not match its hashes.json: not used."
            }
        }
        foreach ($file in $Files | Where-Object { $_.StartsWith($prefix) }) {
            $inner = $file.Substring($prefix.Length)
            if ($inner -notin 'hashes.json', 'game-build.json' -and !$listed.ContainsKey($inner)) { throw "The update ships $file outside its hashes.json." }
        }
    }
}

# The user's settings: every small settings file of the folder that the change does not own.
function Get-Protected($Owned) {
    $set = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($path in $Owned) { [void]$set.Add($path) }
    $result = @{}
    $updatesDir = $updates.TrimEnd('\') + '\'
    foreach ($file in Get-ChildItem -LiteralPath $target -Recurse -File -Force -Include '*.txt', '*.cfg', '*.json', '*.ini') {
        if ($file.FullName.StartsWith($updatesDir, [StringComparison]::OrdinalIgnoreCase)) { continue }
        $relative = $file.FullName.Substring($target.TrimEnd('\').Length + 1)
        if (!$set.Contains($relative)) { $result[$relative] = Get-Sha256 $file.FullName }
    }
    $result
}
function Assert-Protected($Before, $Owned) {
    $after = Get-Protected $Owned
    foreach ($key in $Before.Keys) {
        if ($after[$key] -ne $Before[$key]) { throw "A user setting changed during the update ($key): everything is put back." }
    }
}

# Puts back what the journal's transaction changed: each file it replaced comes back from the backup, each file it added goes.
function Undo-Transaction($Transaction) {
    foreach ($step in @($Transaction.Files)) {
        $path = Join-Path $target $step.Path
        Remove-Aside "$path.new"
        $saved = Join-Path $Transaction.Backup $step.Path
        if ($step.Existed) {
            if (Test-Path -LiteralPath $saved -PathType Leaf) { Remove-Aside $path; Move-Item -LiteralPath $saved -Destination $path }
        } else { Remove-Aside $path }
    }
    Remove-Item -LiteralPath $journal -Force
}

# Replaces $Files with those of $Source and removes $Remove, as one transaction; the replaced files are kept in
# updates\backup-<From> for -Rollback.
function Invoke-Transaction($From, $To, $Source, $Files, $Remove) {
    $backup = Join-Path $updates ('backup-' + $(if ($From) { $From } else { 'unknown' }))
    if ([IO.Path]::GetFullPath($backup) -eq [IO.Path]::GetFullPath($Source)) { throw 'Nothing to change.' }
    Remove-Aside $backup
    $steps = @(foreach ($path in @($Files) + @($Remove)) {
        [pscustomobject]@{ Path = $path; Existed = (Test-Path -LiteralPath (Join-Path $target $path) -PathType Leaf); Remove = $Remove -contains $path }
    })
    $owned = @($steps.Path)
    $protected = Get-Protected $owned
    $transaction = [pscustomobject]@{ From = $From; To = $To; Backup = $backup; Files = $steps }
    $text = $transaction | ConvertTo-Json -Depth 4
    Write-Atomic $journal $text
    try {
        # TwinPort.exe first: a copy that cannot start is the worst place to stop.
        $done = 0
        foreach ($step in @($steps | Sort-Object { $_.Path -ne 'TwinPort.exe' })) {
            # tools/test-update.ps1 cuts the process here, as a power cut would, to check -Recover.
            if ($env:TWINPORT_TEST_CUT_AFTER -and $done++ -eq [int]$env:TWINPORT_TEST_CUT_AFTER) { [Environment]::Exit(70) }
            $path = Join-Path $target $step.Path
            if ($step.Existed) {
                $saved = Join-Path $backup $step.Path
                [void](New-Folder (Split-Path -Parent $saved))
                Move-Item -LiteralPath $path -Destination $saved
            }
            if (!$step.Remove) {
                [void](New-Folder (Split-Path -Parent $path))
                Copy-Item -LiteralPath (Join-Path $Source $step.Path) -Destination "$path.new"
                Move-Item -LiteralPath "$path.new" -Destination $path
            }
        }
        foreach ($step in $steps | Where-Object { !$_.Remove }) {
            if ((Get-Sha256 (Join-Path $target $step.Path)) -ne (Get-Sha256 (Join-Path $Source $step.Path))) { throw "Copy check failed: $($step.Path)" }
        }
        Assert-Protected $protected $owned
        Write-Atomic $lastFile $text
    } catch {
        $why = $_.Exception.Message
        Undo-Transaction $transaction
        throw "TwinPort $From is unchanged: $why"
    }
    Remove-Item -LiteralPath $journal -Force
    # One backup is kept: the one -Rollback uses.
    Get-ChildItem -LiteralPath $updates -Directory -Filter 'backup-*' | Where-Object { $_.FullName -ne $backup } | ForEach-Object { Remove-Aside $_.FullName }
}

if ($Check) {
    $optOut = Join-Path $target 'update-check.txt'  # "off" in it: TwinPort never asks GitHub
    if ((Test-Path -LiteralPath $optOut) -and (Get-Content -Raw -LiteralPath $optOut) -match '^\s*off') { 'update=off' }
    else {
        $cache = Join-Path $updates 'check.json'
        $release = $null
        if (!$Force -and (Test-Path -LiteralPath $cache) -and ((Get-Date) - (Get-Item -LiteralPath $cache).LastWriteTime).TotalHours -lt 24) {
            try { $release = Get-Content -Raw -LiteralPath $cache | ConvertFrom-Json } catch { }
        }
        if (!$release) {
            try { $release = Get-Release; [void](New-Folder $updates); Write-Atomic $cache ($release | ConvertTo-Json) } catch { }
        }
        if (!$release) { 'update=unknown' }
        elseif (Test-Newer $release.Version $Current) { "update=$($release.Version)" }
        else { 'update=none' }
    }
    if (Test-Path -LiteralPath $lastFile) { try { "previous=$((Get-Content -Raw -LiteralPath $lastFile | ConvertFrom-Json).From)" } catch { } }
    return
}

Invoke-WithInstallLock $target {
    if ($Recover) {
        if (!(Test-Path -LiteralPath $journal)) { 'Nothing to recover.'; return }
        $transaction = Get-Content -Raw -LiteralPath $journal | ConvertFrom-Json
        Undo-Transaction $transaction
        Clear-Trash
        "The interrupted change was undone: TwinPort $($transaction.From) is back."
        return
    }
    if (Test-Path -LiteralPath $journal) { throw 'An interrupted update must be undone first: restart TwinPort.' }
    Assert-Closed
    [void](New-Folder $updates)
    Assert-NormalDirectory $updates
    Clear-Trash
    if ($Rollback) {
        if (!(Test-Path -LiteralPath $lastFile)) { throw 'No previous version is kept.' }
        $last = Get-Content -Raw -LiteralPath $lastFile | ConvertFrom-Json
        # Every file that was there before comes back (replaced or removed), every file that was not goes.
        $files = @($last.Files | Where-Object { $_.Existed } | ForEach-Object { $_.Path })
        foreach ($path in $files) { if (!(Test-Path -LiteralPath (Join-Path $last.Backup $path) -PathType Leaf)) { throw "The kept copy of TwinPort $($last.From) is incomplete ($path)." } }
        $added = @($last.Files | Where-Object { !$_.Existed } | ForEach-Object { $_.Path })
        "Going back to TwinPort $($last.From)..."
        Invoke-Transaction $last.To $last.From $last.Backup $files $added
        Remove-Aside $last.Backup
        "TwinPort $($last.From) is back. Restarting."
        return
    }
    if (!$Install) { throw 'Use -Check, -Install, -Rollback or -Recover.' }
    $release = Get-Release
    if (!$Force -and !(Test-Newer $release.Version $Current)) { "TwinPort $Current is up to date."; return }
    "Downloading TwinPort $($release.Version) from GitHub ($([math]::Round($release.Size / 1MB)) MB)..."
    $zip = Join-Path $updates $release.Name
    $part = "$zip.part"
    Remove-Aside $part
    if ($Mirror) { Copy-Item -LiteralPath (Join-Path $Mirror $release.Name) -Destination $part }
    else {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue'
        Invoke-WebRequest -UseBasicParsing -Uri $release.Url -OutFile $part -TimeoutSec 900 -Headers @{ 'User-Agent' = 'TwinPort' }
    }
    if ((Get-Item -LiteralPath $part).Length -ne $release.Size -or (Get-Sha256 $part) -ne $release.Sha256) {
        Remove-Aside $part
        throw 'The download does not match the size and SHA-256 that GitHub gives: not used.'
    }
    Remove-Aside $zip
    Move-Item -LiteralPath $part -Destination $zip
    'Download verified (SHA-256). Checking the files...'
    $staging = Join-Path $updates "staging-$($release.Version)"
    try {
        $files = Expand-Package $zip $staging
        Assert-Package $staging $files
        "Installing TwinPort $($release.Version)..."
        Invoke-Transaction $Current $release.Version $staging $files @()
    } finally {
        Remove-Aside $staging
        Remove-Aside $zip
    }
    "TwinPort $($release.Version) is installed. Restarting."
}
