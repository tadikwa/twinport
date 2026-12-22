# TwinPort updates, from the official GitHub releases only (GitHub is TwinPort's only distribution channel).
#   -Check     prints update=<version> (none, or unknown when offline) and previous=<version>; one request a day at most
#   -Install   downloads the latest release, checks its size and SHA-256 against what GitHub gives, extracts it under
#              updates\ refusing any unsafe path, verifies it and prepares the change: nothing in TwinPort changes yet
#   -Rollback  prepares the return to the version the last update replaced
#   -Apply     makes the prepared change once TwinPort.exe has closed (-WaitPid), then starts TwinPort.exe (-Then args)
#   -Recover   finishes or undoes a change that a crash or a power cut interrupted (TwinPort.exe runs it at start)
# Why an interruption cannot leave TwinPort unusable:
#   - every file is swapped by one rename (MoveFileEx): each path always holds the whole old file or the whole new one;
#   - the change is applied and recovered by a copy of this script in updates\engine, written before the journal;
#   - the journal (updates\transaction.json) lists each file with its old and new SHA-256: recovery restores by hash,
#     removes only what the change created, and keeps the journal (Play blocked) when an original cannot be proven;
#   - one commit point, the rename of updates\txn-<id>\last.json to updates\last.json: before it, recovery puts the
#     old version back; after it, recovery only cleans up. The previous backup is removed only after it.
# Obsolete files: inventory.json (written by stage.ps1) lists every file a version ships with its SHA-256. A file the
# new version no longer ships is removed only if the installed version shipped it and it is unchanged; a shipped file
# the player changed stays in place, or is copied to updates\kept\<version>\<transaction>\ when the new version replaces it.
# The player's settings are never in an accepted package, and their hashes are compared before and after.
# -Api (a JSON file) and -Mirror (a folder holding the release ZIP) let tools/test-update.ps1 run offline: the URL,
# size and SHA-256 checks stay the same.
param([switch]$Check, [switch]$Install, [switch]$Rollback, [switch]$Apply, [switch]$Recover, [switch]$Force,
      [string]$Current = '', [int]$WaitPid = 0, [string]$Then = '',
      [string]$Api = 'https://api.github.com/repos/tadikwa/twinport/releases/latest', [string]$Mirror)
. "$PSScriptRoot\common.ps1"

# The engine of a change runs from updates\engine, every other call from app\.
$engineRun = (Split-Path -Leaf $PSScriptRoot) -eq 'engine'
$target = (Resolve-Path -LiteralPath $(if ($engineRun) { "$PSScriptRoot\..\.." } else { "$PSScriptRoot\.." })).ProviderPath.TrimEnd('\')
$updates = Join-Path $target 'updates'
# The test hooks below work only in a bench install holding this marker (tools/test-update.ps1); no package ships it.
$testBench = Test-Path -LiteralPath (Join-Path $target 'twinport-test-bench.txt') -PathType Leaf
$engine = Join-Path $updates 'engine'
if ($engineRun -and [IO.Path]::GetFullPath($PSScriptRoot).TrimEnd('\') -ne $engine) { throw 'Unexpected engine folder.' }
$journal = Join-Path $updates 'transaction.json'
$lastFile = Join-Path $updates 'last.json'
$OfficialApi = 'https://api.github.com/repos/tadikwa/twinport/releases/latest'
$DownloadPrefix = 'https://github.com/tadikwa/twinport/releases/download/'
$MaxZip = 512MB
$MaxFiles = 4000
# The only paths a TwinPort ZIP may hold: anything else (user settings, absolute paths, .., drive letters, ADS
# colons, backslashes, hidden names) refuses the whole package.
$Segment = '[A-Za-z0-9_+-](?:[A-Za-z0-9_.+-]*[A-Za-z0-9_+-])?'  # no leading or trailing dot (., .., "name.")
$Inner = "(?:$Segment/)*$Segment"
$Allowed = "\ATwinPort/(?:TwinPort\.exe|README\.txt|THIRD_PARTY_NOTICES\.md|versions\.json|inventory\.json|app/[A-Za-z0-9_-]+\.ps1|" +
           "lang/[A-Za-z0-9_-]+\.ini|licenses/$Inner|payload/runtimes\.json|payload/[0-9]+\.[0-9]+\.[0-9]+/$Inner)\z"
# Inside the payload: what the player chose and what play.ps1 copies from their own VODKA.
# Windows device names (CON, NUL, COM1...) are refused anywhere.
$Denied = '(?i)^TwinPort/payload/[^/]+/(?:coop-external-mods\.txt$|shader-replace/|.*\.log$)|/(?:con|prn|aux|nul|com[0-9]|lpt[0-9])(?:\.[^/]*)?(?:/|$)'
# Not $Sha: names ignore case, and common.ps1's Invoke-WithInstallLock has a $sha its callees would see.
$HexSha = '\A[0-9A-F]{64}\z'

# "1.0.0-beta2" < "1.0.0"; numbers inside the pre-release compare as numbers. $null when not a version.
function Get-VersionKey($Version) {
    if ("$Version" -notmatch '\Av?([0-9]{1,6})\.([0-9]{1,6})\.([0-9]{1,6})(?:-([0-9A-Za-z.-]{1,40}))?\z') { return $null }
    $pre = if ($Matches[4]) { '0' + [regex]::Replace($Matches[4], '[0-9]+', { param($m) $m.Value.PadLeft(8, '0') }) } else { '1' }
    '{0:D6}.{1:D6}.{2:D6}.{3}' -f [int]$Matches[1], [int]$Matches[2], [int]$Matches[3], $pre
}
function Test-Newer($Candidate, $Installed) {
    $a = Get-VersionKey $Candidate; $b = Get-VersionKey $Installed
    $a -and $b -and [string]::CompareOrdinal($a, $b) -gt 0
}
# A package path ("app/update.ps1", relative to the TwinPort folder) that a TwinPort ZIP may hold.
function Test-PackagePath($Path) { "TwinPort/$Path" -cmatch $Allowed -and "TwinPort/$Path" -notmatch $Denied }
function Get-Full($Path) { Join-Path $target $Path.Replace('/', '\') }
function Assert-InstallSource {
    if (!$Mirror) {
        if ($Api -cne $OfficialApi) { throw 'Installation requires the official GitHub release API.' }
    } elseif (!(Test-Path -LiteralPath $Api -PathType Leaf)) {
        throw 'An offline mirror requires local release metadata.'
    }
    if (!(Get-VersionKey $Current)) { throw 'The installed TwinPort version is required for an update.' }
}

# Check existing entries without interpreting inaccessible ones as absent.
function Get-UpdateItem($Path) {
    try { Get-Item -LiteralPath $Path -Force -ErrorAction Stop }
    catch [System.Management.Automation.ItemNotFoundException] { $null }
}
function Assert-UpdateDirectoryPath($Path) {
    for ($p = $Path; $p; $p = Split-Path -Parent $p) {
        $item = Get-UpdateItem $p
        if ($null -ne $item -and (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint))) {
            throw "An update directory is not an ordinary directory: $p"
        }
    }
}
# Do not treat a directory in a file's place as an absent file in the journal.
function Assert-UpdateDestination($Path) {
    Assert-UpdateDirectoryPath (Split-Path -Parent $Path)
    $item = Get-UpdateItem $Path
    if ($null -ne $item -and ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint))) {
        throw "An update file is not an ordinary file: $Path"
    }
}

Add-Type -Namespace TwinPortUpdate -Name Native -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern bool MoveFileExW(string from, string to, int flags);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern bool CreateHardLinkW(string link, string existing, IntPtr security);
'@
# One rename, written through: the destination holds the old file or the new one, never nothing.
function Move-Atomic($From, $To, [switch]$Replace) {
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $To))
    if (![TwinPortUpdate.Native]::MoveFileExW($From, $To, 8 + [int][bool]$Replace)) {  # WRITE_THROUGH (+ REPLACE_EXISTING)
        throw "Cannot move $From to $To (Windows error $([Runtime.InteropServices.Marshal]::GetLastWin32Error()))."
    }
}
function New-Folder($Path) { [void][IO.Directory]::CreateDirectory($Path); $Path }
function Get-Sha256($Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }
function Get-FileSha($Path) { if (Test-Path -LiteralPath $Path -PathType Leaf) { Get-Sha256 $Path } else { '' } }
# Copies $Count bytes at most from a stream to a new file, flushed to the disk.
function Save-Stream($In, $To, [long]$Count, $Why) {
    $out = [IO.File]::Open($To, 'CreateNew', 'Write', 'None')
    try {
        $buffer = New-Object byte[] 1048576
        [long]$total = 0
        while (($n = $In.Read($buffer, 0, $buffer.Length)) -gt 0) {
            $total += $n
            if ($total -gt $Count) { throw $Why }
            $out.Write($buffer, 0, $n)
        }
        $out.Flush($true)
    } finally { $out.Dispose() }
}
function Copy-Durable($From, $To) {
    [void](New-Folder (Split-Path -Parent $To))
    $in = [IO.File]::OpenRead($From)
    try { Save-Stream $in $To ([long]::MaxValue) '' } finally { $in.Dispose() }
}
# The copy a change keeps of a file it replaces: a hard link (no space, no time), a flushed copy where links fail.
function Save-Backup($From, $To) {
    [void](New-Folder (Split-Path -Parent $To))
    if (![TwinPortUpdate.Native]::CreateHardLinkW($To, $From, [IntPtr]::Zero)) { Copy-Durable $From $To }
}
function Write-Durable($Path, $Text) {
    $tmp = "$Path.tmp"
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force }
    $bytes = (New-Object Text.UTF8Encoding $false).GetBytes($Text)
    [void](New-Folder (Split-Path -Parent $Path))
    $stream = [IO.File]::Open($tmp, 'CreateNew', 'Write', 'None')
    try { $stream.Write($bytes, 0, $bytes.Length); $stream.Flush($true) } finally { $stream.Dispose() }
    Move-Atomic $tmp $Path -Replace
}
# A file in use can be renamed, not deleted: removed files go to updates\trash first.
function Remove-Aside($Path) {
    if (!(Test-Path -LiteralPath $Path)) { return }
    $trash = New-Folder (Join-Path $updates 'trash')
    $aside = Join-Path $trash ([guid]::NewGuid().ToString('N'))
    Move-Item -LiteralPath $Path -Destination $aside
    Remove-Item -LiteralPath $aside -Recurse -Force -ErrorAction SilentlyContinue
}
function Clear-Trash { Remove-Item -LiteralPath (Join-Path $updates 'trash') -Recurse -Force -ErrorAction SilentlyContinue }
# tools/test-update.ps1 stops the process at a named point, as a power cut would.
function Test-Cut($Label) { if ($testBench -and $env:TWINPORT_TEST_CUT -and $env:TWINPORT_TEST_CUT -ceq $Label) { [Environment]::Exit(70) } }
# tools/test-update.ps1 makes a cleanup step fail, as a locked file would.
function Test-Fail($Label) { if ($testBench -and $env:TWINPORT_TEST_FAIL -and $env:TWINPORT_TEST_FAIL -ceq $Label) { throw "Test failure at $Label" } }
# Folders left empty by a removal (an old payload version) go, never one with a player's file in it.
function Remove-EmptyParents($Path) {
    for ($p = Split-Path -Parent $Path; $p.Length -gt $target.Length; $p = Split-Path -Parent $p) {
        if (!(Test-Path -LiteralPath $p) -or @(Get-ChildItem -LiteralPath $p -Force).Count) { break }
        Remove-Item -LiteralPath $p -Force
    }
}
function Get-BackupPath($Dir, $Path) { Join-Path $Dir "backup\$($Path.Replace('/', '\'))" }
function Get-StagedPath($Dir, $Path) { Join-Path $Dir "staging\$($Path.Replace('/', '\'))" }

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
    $asset = @($release.assets | Where-Object { $_.name -ceq $name })
    if ($asset.Count -ne 1) { throw "The release $tag has no $name." }
    $asset = $asset[0]
    if ("$($asset.browser_download_url)" -cne "$DownloadPrefix$tag/$name") { throw 'The download is not a TwinPort GitHub release file: not used.' }
    if ("$($asset.digest)" -cnotmatch '\Asha256:([0-9a-fA-F]{64})\z') { throw 'GitHub gives no SHA-256 for this release: not used.' }
    $sha = $Matches[1].ToUpperInvariant()
    $size = [long]$asset.size
    if ($size -le 0 -or $size -gt $MaxZip) { throw "Unexpected size for $name." }
    [pscustomobject]@{ Version = $version; Tag = $tag; Name = $name; Url = "$($asset.browser_download_url)"; Sha256 = $sha; Size = $size }
}
# The release ZIP, never more bytes than GitHub announced.
function Save-Release($Release, $To) {
    $why = 'The download is larger than GitHub announced: not used.'
    if ($Mirror) {
        $in = [IO.File]::OpenRead((Join-Path $Mirror $Release.Name))
        try { Save-Stream $in $To $Release.Size $why } finally { $in.Dispose() }
        return
    }
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $request = [Net.HttpWebRequest]::Create($Release.Url)
    $request.UserAgent = 'TwinPort'; $request.Timeout = 30000; $request.ReadWriteTimeout = 60000
    $response = $request.GetResponse()
    try {
        if ($response.ResponseUri.Scheme -cne 'https') { throw 'The download left HTTPS: not used.' }
        $in = $response.GetResponseStream()
        try { Save-Stream $in $To $Release.Size $why } finally { $in.Dispose() }
    } finally { $response.Dispose() }
}

function Assert-Closed {
    if ($testBench -and $env:TWINPORT_TEST_IGNORE_RUNNING -ceq '1') { return }  # tools/test-update.ps1 runs while a game may be played
    $running = @(Get-Process -Name 'vodka-coop', 'vodka', 'vodka-launcher', 'TwinPortClient' -ErrorAction SilentlyContinue)
    if ($running) { throw "Close $(($running.ProcessName | Sort-Object -Unique) -join ', ') before changing TwinPort's version." }
}

# Extracts the TwinPort/ folder of the ZIP into $To; returns the package paths ("app/update.ps1").
function Expand-Package($Zip, $To) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $root = [IO.Path]::GetFullPath((New-Folder $To)).TrimEnd('\') + '\'
    $files = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    $folders = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    $entries = New-Object Collections.Generic.List[object]
    $archive = [IO.Compression.ZipFile]::OpenRead($Zip)
    try {
        if ($archive.Entries.Count -gt $MaxFiles) { throw 'Too many files in the update.' }
        # Every name is checked before the first byte is written.
        [long]$total = 0
        foreach ($entry in $archive.Entries) {
            $name = $entry.FullName
            if ($name.EndsWith('/')) {  # a folder: only under TwinPort/, created with its files
                if ($name -cnotmatch "\ATwinPort/(?:$Segment/)*\z") { throw "Unsafe path in the update: $name" }
                if ($name.Length -gt 9) { [void]$folders.Add($name.Substring(9).TrimEnd('/')) }
                continue
            }
            if ($name -cnotmatch $Allowed -or $name -match $Denied) { throw "Unexpected path in the update: $name" }
            $relative = $name.Substring(9)
            if (!$files.Add($relative)) { throw "Path twice in the update: $name" }
            for ($p = $relative; ($i = $p.LastIndexOf('/')) -gt 0;) { $p = $p.Substring(0, $i); [void]$folders.Add($p) }
            if ($entry.Length -lt 0) { throw "Unexpected size in the update: $name" }
            $total += $entry.Length
            if ($total -gt 2GB) { throw 'The update is too large once extracted.' }
            $entries.Add($entry)
        }
        foreach ($folder in $folders) { if ($files.Contains($folder)) { throw "A file and a folder share a path in the update: $folder" } }
        foreach ($entry in $entries) {
            $path = [IO.Path]::GetFullPath((Join-Path $root $entry.FullName.Substring(9).Replace('/', '\')))
            if (!$path.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe path in the update: $($entry.FullName)" }
            [void](New-Folder (Split-Path -Parent $path))
            $in = $entry.Open()
            try { Save-Stream $in $path $entry.Length "The update's $($entry.FullName) is larger than its ZIP says." } finally { $in.Dispose() }
        }
    } finally { $archive.Dispose() }
    , @($files)
}

function Read-Json($Path) {
    try { Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json } catch { throw "Unreadable file in the update: $Path" }
}
# An inventory.json as path -> SHA-256, or $null when it is missing or not valid (then nothing is removed as obsolete).
function Read-Inventory($Path) {
    $item = Get-UpdateItem $Path
    if ($null -eq $item -or $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $null }
    try { $json = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json } catch { return $null }
    $result = New-Object 'Collections.Generic.Dictionary[string,string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in $json.PSObject.Properties) {
        if (!(Test-PackagePath $entry.Name) -or $entry.Name -eq 'inventory.json' -or "$($entry.Value)" -cnotmatch $HexSha -or $result.ContainsKey($entry.Name)) { return $null }
        $result[$entry.Name] = "$($entry.Value)"
    }
    , $result
}
# The package must be complete and match its own inventory.json, versions.json, runtimes.json and payload hashes.json.
function Assert-Package($Dir, $Files) {
    foreach ($needed in 'TwinPort.exe', 'versions.json', 'inventory.json', 'app/common.ps1', 'app/status.ps1', 'app/switch-mode.ps1', 'app/update.ps1') {
        if ($Files -notcontains $needed) { throw "The update has no $needed." }
    }
    $shipped = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($file in $Files) { [void]$shipped.Add($file) }
    $inventory = Read-Inventory (Join-Path $Dir 'inventory.json')
    if (!$inventory) { throw 'The update''s inventory.json is not valid.' }
    foreach ($file in $Files) {
        if ($file -ne 'inventory.json' -and $inventory[$file] -ne (Get-Sha256 (Join-Path $Dir $file.Replace('/', '\')))) { throw "The update's $file does not match its inventory.json: not used." }
    }
    foreach ($file in $inventory.Keys) { if (!$shipped.Contains($file)) { throw "The update's inventory.json lists $file, which it does not ship." } }
    $versions = @((Read-Json (Join-Path $Dir 'versions.json')).PSObject.Properties)
    if (!$versions.Count) { throw 'The update''s versions.json is empty.' }
    foreach ($entry in $versions) {
        if ($entry.Name -cnotmatch $HexSha -or "$($entry.Value)" -cnotmatch '\A[0-9]+\.[0-9]+\.[0-9]+\z' -or
            !$shipped.Contains("payload/$($entry.Value)/hashes.json")) { throw "The update's versions.json is not valid ($($entry.Name))." }
    }
    if ($shipped.Contains('payload/runtimes.json')) {
        foreach ($entry in (Read-Json (Join-Path $Dir 'payload\runtimes.json')).PSObject.Properties) {
            if ($entry.Name -cnotmatch "\A$Inner\z" -or "$($entry.Value)" -cnotmatch $HexSha) { throw "The update's runtimes.json is not valid ($($entry.Name))." }
        }
    }
    $manifests = @($Files | Where-Object { $_ -cmatch '\Apayload/[0-9]+\.[0-9]+\.[0-9]+/hashes\.json\z' })
    if (!$manifests) { throw 'The update has no payload hashes.json.' }
    foreach ($manifest in $manifests) {
        $prefix = $manifest.Substring(0, $manifest.Length - 'hashes.json'.Length)
        $listed = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
        foreach ($file in (Read-Json (Join-Path $Dir $manifest.Replace('/', '\'))).PSObject.Properties) {
            if ($file.Name -cnotmatch "\A$Inner\z" -or "$($file.Value)" -cnotmatch $HexSha -or !$listed.Add($file.Name)) {
                throw "The update's $manifest is not valid ($($file.Name))."
            }
            if ($file.Name.StartsWith('shader-replace/')) { continue }  # copied from the player's VODKA by play.ps1
            if (!$shipped.Contains($prefix + $file.Name) -or (Get-Sha256 (Join-Path $Dir ($prefix + $file.Name).Replace('/', '\'))) -ne $file.Value) {
                throw "The update's $prefix$($file.Name) does not match its hashes.json: not used."
            }
        }
        foreach ($file in $Files | Where-Object { $_.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase) }) {
            $inner = $file.Substring($prefix.Length)
            if ($inner -notin 'hashes.json', 'game-build.json' -and !$listed.Contains($inner)) { throw "The update ships $file outside its hashes.json." }
        }
    }
}

# The user's settings: every small settings file of the folder that the change does not own.
function Get-Protected($Owned) {
    $set = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($path in $Owned) { [void]$set.Add($path) }
    $result = @{}
    $updatesDir = $updates + '\'
    foreach ($file in Get-ChildItem -LiteralPath $target -Recurse -File -Force) {
        if ($file.Extension -notin '.txt', '.cfg', '.json', '.ini') { continue }  # not -Include: Windows PowerShell 5.1 ignores it here
        if ($file.FullName.StartsWith($updatesDir, [StringComparison]::OrdinalIgnoreCase)) { continue }
        $relative = $file.FullName.Substring($target.Length + 1).Replace('\', '/')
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

# A journal or last.json, checked before anything trusts it. Its folders come from its id, never from the file.
function Read-Record($Path) {
    $item = Get-UpdateItem $Path
    if ($null -eq $item) { return $null }
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Not an ordinary file: $Path" }
    try { $record = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json } catch { throw "Unreadable: $Path" }
    $bad = "Not a valid TwinPort update record: $Path"
    if ($record.Schema -ne 2 -or "$($record.Id)" -cnotmatch '\A[0-9a-f]{32}\z' -or
        ("$($record.PreviousId)" -and "$($record.PreviousId)" -cnotmatch '\A[0-9a-f]{32}\z') -or
        !(Get-VersionKey $record.From) -or !(Get-VersionKey $record.To)) { throw $bad }
    $seen = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($step in @($record.Files)) {
        $old = "$($step.Old)"; $new = "$($step.New)"
        if (!(Test-PackagePath "$($step.Path)") -or !$seen.Add("$($step.Path)") -or ($old -and $old -cnotmatch $HexSha) -or
            !(($step.Action -ceq 'put' -and $new -cmatch $HexSha -and $old -cne $new) -or ($step.Action -ceq 'remove' -and !$new -and $old))) { throw $bad }
    }
    $record
}
function Read-Last { try { Read-Record $lastFile } catch { $null } }  # a damaged last.json only loses the rollback
function Get-TransactionDir($Id) {  # its backup and staging folders are read and written: never through a link
    $dir = Join-Path $updates "txn-$Id"
    foreach ($p in $dir, (Join-Path $dir 'staging'), (Join-Path $dir 'backup')) { Assert-UpdateDirectoryPath $p }
    $dir
}

# --- prepare: nothing in TwinPort changes here
# A file the change puts in place; a player's change to the current file is copied to updates\kept first.
function Add-Put($Path, $Source, $Inventory, $From) {
    $full = Get-Full $Path
    Assert-UpdateDestination $full
    $old = Get-FileSha $full
    $new = Get-Sha256 $Source
    if ($old -eq $new) { return }
    if ($old -and $Path -ne 'inventory.json' -and (!$Inventory -or $Inventory[$Path] -ne $old)) {
        $script:Kept.Add([pscustomobject]@{ Path = $Path; Hash = $old })
    }
    $script:Steps.Add([pscustomobject]@{ Path = $Path; Action = 'put'; Old = $old; New = $new })
}
# A file the change removes, only if it is still the one TwinPort shipped.
function Add-Remove($Path, $Shipped) {
    $full = Get-Full $Path
    Assert-UpdateDestination $full
    $old = Get-FileSha $full
    if (!$old) { return }
    if ($old -ne $Shipped) { $script:Notes.Add("Kept, changed by you: $Path"); return }
    $script:Steps.Add([pscustomobject]@{ Path = $Path; Action = 'remove'; Old = $old; New = '' })
}
# Writes the record, the engine, then the journal: from the journal on, the change can always be finished or undone.
function Save-Prepared($Id, $From, $To, $PreviousId) {
    foreach ($item in $script:Kept) {
        $keptRoot = Join-Path $updates "kept\$From\$Id"
        $kept = Join-Path $keptRoot $item.Path.Replace('/', '\')
        Assert-UpdateDestination $kept
        Copy-Durable (Get-Full $item.Path) $kept
        if ((Get-Sha256 $kept) -cne $item.Hash) { throw "The user copy of $($item.Path) changed while preparing." }
        $script:Notes.Add("Your changed $($item.Path) is kept in updates\kept\$From\$Id.")
    }
    # TwinPort.exe first: a copy of TwinPort that cannot start is the worst place to stop.
    $steps = @($script:Steps | Sort-Object { $_.Path -ne 'TwinPort.exe' }, { $_.Path })
    $text = [pscustomobject]@{ Schema = 2; Id = $Id; From = $From; To = $To; PreviousId = $PreviousId; Files = $steps } | ConvertTo-Json -Depth 4
    Write-Durable (Join-Path (Get-TransactionDir $Id) 'last.json') $text
    if (Test-Path -LiteralPath $engine) { Remove-Aside $engine }
    foreach ($file in 'update.ps1', 'common.ps1') { Copy-Durable (Join-Path $PSScriptRoot $file) (Join-Path $engine $file) }
    Test-Cut 'before-journal'
    Write-Durable $journal $text
    $script:Notes
}

# --- apply, finish, undo
# The two records have the same bytes from preparation. An unavailable record is
# not evidence of which side of the commit we are on. Keep the journal and retry.
function Test-Committed($Record) {
    $dir = Get-TransactionDir $Record.Id
    Assert-UpdateDirectoryPath $dir
    $candidate = Join-Path $dir 'last.json'
    $last = Read-Record $lastFile
    $pending = Read-Record $candidate
    $expected = Get-Sha256 $journal
    if ($last -and $last.Id -ceq $Record.Id) {
        if ($pending -or (Get-Sha256 $lastFile) -cne $expected) {
            throw 'Inconsistent committed update record: Play stays blocked.'
        }
        return $true
    }
    if (!$pending -or (Get-Sha256 $candidate) -cne $expected -or "$($last.Id)" -cne "$($Record.PreviousId)") {
        throw 'Cannot prove which version is installed: Play stays blocked.'
    }
    return $false
}

function Remove-Journal {
    Remove-Item -LiteralPath $journal -Force -ErrorAction Stop
}

# A prepared change can be abandoned without touching the installation. For a
# journal made by older engines, additionally require all put sources to remain.
function Test-Unstarted($Record) {
    $dir = Get-TransactionDir $Record.Id
    if ((Get-UpdateItem (Join-Path $dir 'apply.started')) -or (Get-UpdateItem (Join-Path $dir 'backup'))) { return $false }
    foreach ($step in @($Record.Files)) {
        if ($step.Action -ceq 'put' -and !(Get-UpdateItem (Get-StagedPath $dir $step.Path))) { return $false }
    }
    return $true
}

function Assert-Installed($Record) {
    foreach ($step in @($Record.Files)) {
        $full = Get-Full $step.Path
        Assert-UpdateDestination $full
        if ((Get-FileSha $full) -cne $step.New) { throw "The committed $($step.Path) is missing or different: Play stays blocked." }
    }
}
# After the commit. Nothing here may undo the change or block Play: what cannot be removed now goes at the next update.
function Complete-Transaction($Record) {
    Remove-Journal
    Test-Cut 'cleanup'
    $left = 0
    foreach ($path in @((Join-Path (Get-TransactionDir $Record.Id) 'staging')) + @($Record.PreviousId | Where-Object { $_ } | ForEach-Object { Get-TransactionDir $_ })) {
        try { Test-Fail 'cleanup'; Remove-Aside $path } catch { $left++ }
    }
    Clear-Trash
    if ($left -or (Test-Path -LiteralPath $journal)) { 'Some files of the finished update could not be removed yet: TwinPort removes them later.' }
}
# Puts each file of the record back as it was, by hash; removes only what the change created. Repeatable.
function Undo-Transaction($Record) {
    $dir = Get-TransactionDir $Record.Id
    $steps = if (Test-Unstarted $Record) { @() } else { @($Record.Files) }
    $steps = @($steps)
    [array]::Reverse($steps)
    $problems = @()
    $done = 0
    foreach ($step in $steps) {
        Test-Cut "undo$done"; $done++
        $full = Get-Full $step.Path
        $saved = Get-BackupPath $dir $step.Path
        try {
            Assert-UpdateDestination $full
            $now = Get-FileSha $full
            if ($now -eq $step.Old) { continue }
            if (!$step.Old) {  # a file the change added
                if ($now -eq $step.New) { Remove-Aside $full; Remove-EmptyParents $full } else { "Left in place, not TwinPort's: $($step.Path)" }
                continue
            }
            if ($now -and $now -ne $step.New) { throw 'neither the old nor the new file is there' }
            if ((Get-FileSha $saved) -ne $step.Old) { throw 'its kept copy is missing or different' }
            # TwinPort.exe runs this recovery, and Windows replaces a running file only while a second link to it exists.
            if ($now) { [void][TwinPortUpdate.Native]::CreateHardLinkW((Join-Path (New-Folder (Join-Path $updates 'trash')) ([guid]::NewGuid().ToString('N'))), $full, [IntPtr]::Zero) }
            Move-Atomic $saved $full -Replace:([bool]$now)
        } catch { $problems += "$($step.Path): $($_.Exception.Message)" }
    }
    if ($problems) { throw "TwinPort could not be put back as it was: Play stays blocked. Close what uses these files, then restart TwinPort.`n$($problems -join "`n")" }
    # Every file is back. The change's folder goes only once the journal is gone, so a later recovery still finds it.
    Remove-Journal
    try { Test-Fail 'undo-cleanup'; Remove-Aside $dir } catch { }
    Clear-Trash
}
function Invoke-Apply($Record) {
    $dir = Get-TransactionDir $Record.Id
    $steps = @($Record.Files)
    if (!(Test-Unstarted $Record)) { throw 'This change was already started: it is undone instead.' }
    foreach ($step in $steps) {
        $full = Get-Full $step.Path
        Assert-UpdateDestination $full
        if ((Get-FileSha $full) -cne $step.Old) { throw "$($step.Path) changed since the update was prepared." }
    }
    $owned = @($steps | ForEach-Object { $_.Path })
    $protected = Get-Protected $owned
    Write-Durable (Join-Path $dir 'apply.started') $Record.Id
    $done = 0
    foreach ($step in $steps) {
        Test-Cut "step$done"; $done++
        $full = Get-Full $step.Path
        Assert-UpdateDestination $full
        if ((Get-FileSha $full) -ne $step.Old) { throw "$($step.Path) changed since the update was prepared." }
        if ($step.Action -eq 'remove') { Move-Atomic $full (Get-BackupPath $dir $step.Path); continue }
        $staged = Get-StagedPath $dir $step.Path
        if ((Get-FileSha $staged) -ne $step.New) { throw "The prepared $($step.Path) is missing or different." }
        if ($step.Old) { Save-Backup $full (Get-BackupPath $dir $step.Path) }
        Move-Atomic $staged $full -Replace:([bool]$step.Old)
    }
    foreach ($step in $steps) {
        if ((Get-FileSha (Get-Full $step.Path)) -ne $step.New) { throw "Copy check failed: $($step.Path)" }
    }
    Assert-Protected $protected $owned
    foreach ($step in $steps | Where-Object { $_.Action -eq 'remove' }) { Remove-EmptyParents (Get-Full $step.Path) }
    Test-Cut 'before-commit'
    Move-Atomic (Join-Path $dir 'last.json') $lastFile -Replace  # the commit
    Test-Cut 'after-commit'
}
# After a cut: finished if the commit was reached, undone otherwise.
function Resolve-Journal {
    $record = Read-Record $journal
    if (Test-Committed $record) { Assert-Installed $record; Complete-Transaction $record; "TwinPort $($record.To) is installed." }
    else { Undo-Transaction $record; "The interrupted change was undone: TwinPort $($record.From) is back." }
}

if ($Check) {
    $optOut = Join-Path $target 'update-check.txt'  # "off" in it: TwinPort never asks GitHub
    if ((Test-Path -LiteralPath $optOut) -and (Get-Content -Raw -LiteralPath $optOut) -match '^\s*off') { 'update=off' }
    else {
        $cache = Join-Path $updates 'check.json'
        $release = $null
        if (!$Force -and (Test-Path -LiteralPath $cache -PathType Leaf) -and ((Get-Date) - (Get-Item -LiteralPath $cache).LastWriteTime).TotalHours -lt 24) {
            try { $release = Get-Content -Raw -LiteralPath $cache | ConvertFrom-Json } catch { }
        }
        if (!$release) {
            try {
                $release = Get-Release
                # Written only while no change runs: a change owns updates\ as long as it holds the lock.
                Invoke-WithInstallLock $target { Assert-UpdateDirectoryPath $updates; Write-Durable $cache ($release | ConvertTo-Json) }
            } catch { }
        }
        if (!$release) { 'update=unknown' }
        elseif (Test-Newer $release.Version $Current) { "update=$($release.Version)" }
        else { 'update=none' }
    }
    if (!(Test-Path -LiteralPath $journal)) {
        $last = Read-Last
        if ($last -and $last.To -ceq $Current) { "previous=$($last.From)" }
    }
    return
}

$restart = $false  # only once the previous window is proven closed: never a second one beside it
try {
    if ($Apply -and $WaitPid) {  # TwinPort.exe cannot be replaced while it runs
        try { $launcher = [Diagnostics.Process]::GetProcessById($WaitPid) } catch [ArgumentException] { $launcher = $null }  # already gone
        if ($launcher -and !$launcher.WaitForExit(30000)) { throw 'TwinPort did not close within 30 seconds: nothing was changed.' }
        $restart = $true
    }
    Invoke-WithInstallLock $target {
        Assert-NormalDirectory $target
        Assert-UpdateDirectoryPath $updates
        Assert-UpdateDirectoryPath (Join-Path $updates 'trash')
        if ($Recover) {
            if (!(Test-Path -LiteralPath $journal)) { 'Nothing to recover.'; return }
            Resolve-Journal
            return
        }
        if ($Apply) {
            $record = Read-Record $journal
            if (!$record) { throw 'Nothing prepared.' }
            if (Test-Committed $record) { Resolve-Journal; return }
            Assert-Closed  # checked at preparation too: the game may have been started since
            try { Invoke-Apply $record }
            catch {  # before the commit only: a committed change is never undone
                $why = $_.Exception.Message
                if (!(Test-Committed $record)) { Undo-Transaction $record; throw "TwinPort $($record.From) is unchanged: $why" }
                Assert-Installed $record
            }
            Complete-Transaction $record
            "TwinPort $($record.To) is installed."
            return
        }
        if (Test-Path -LiteralPath $journal) { throw 'An interrupted update must be finished first: restart TwinPort.' }
        Assert-Closed
        [void](New-Folder $updates)
        try { $last = Read-Record $lastFile } catch { $last = $null; Remove-Aside $lastFile }  # damaged: only the rollback is lost
        # Folders of changes that never reached their journal, or left by a cleanup that failed: only the backup of
        # the last committed one is kept.
        foreach ($old in Get-ChildItem -LiteralPath $updates -Directory -Filter 'txn-*') {
            if ($last -and $old.Name -cne "txn-$($last.Id)") { Remove-Aside $old.FullName }
            elseif ($last) { Remove-Aside (Join-Path $old.FullName 'staging') }
        }
        Clear-Trash
        $script:Steps = New-Object Collections.Generic.List[object]
        $script:Notes = New-Object Collections.Generic.List[string]
        $script:Kept = New-Object Collections.Generic.List[object]
        $id = [guid]::NewGuid().ToString('N')
        $dir = Get-TransactionDir $id
        Assert-UpdateDirectoryPath $dir
        $inventory = Read-Inventory (Get-Full 'inventory.json')
        try {
            if ($Rollback) {
                if (!(Get-VersionKey $Current)) { throw 'The installed TwinPort version is required for a rollback.' }
                if (!$last) { throw 'No previous version is kept.' }
                if ($last.To -cne $Current) { throw "The kept version belongs to TwinPort $($last.To), not to this TwinPort $Current." }
                $kept = Get-TransactionDir $last.Id
                Assert-UpdateDirectoryPath (Join-Path $kept 'backup')
                "Going back to TwinPort $($last.From)..."
                foreach ($step in @($last.Files)) {
                    if (!$step.Old) { Add-Remove $step.Path $step.New; continue }  # a file the update added
                    $saved = Get-BackupPath $kept $step.Path
                    if ((Get-FileSha $saved) -ne $step.Old) { throw "The kept copy of TwinPort $($last.From) is incomplete ($($step.Path))." }
                    $staged = Get-StagedPath $dir $step.Path
                    Copy-Durable $saved $staged
                    Add-Put $step.Path $staged $inventory $Current
                }
                Save-Prepared $id $Current $last.From $last.Id
                "TwinPort $($last.From) is ready: TwinPort restarts to put it back."
                return
            }
            if (!$Install) { throw 'Use -Check, -Install, -Rollback, -Apply or -Recover.' }
            Assert-InstallSource
            $release = Get-Release
            if (!(Test-Newer $release.Version $Current)) { "TwinPort $Current is up to date."; return }  # never older, even with -Force
            "Downloading TwinPort $($release.Version) from GitHub ($([math]::Round($release.Size / 1MB)) MB)..."
            $zip = Join-Path (New-Folder $dir) $release.Name
            Save-Release $release $zip
            if ((Get-Item -LiteralPath $zip).Length -ne $release.Size -or (Get-Sha256 $zip) -ne $release.Sha256) {
                throw 'The download does not match the size and SHA-256 that GitHub gives: not used.'
            }
            'Download verified (SHA-256). Checking the files...'
            $staging = Join-Path $dir 'staging'
            $files = Expand-Package $zip $staging
            Assert-Package $staging $files
            Remove-Aside $zip
            foreach ($file in $files) { Add-Put $file (Get-StagedPath $dir $file) $inventory $Current }
            if ($inventory) {
                $shipped = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
                foreach ($file in $files) { [void]$shipped.Add($file) }
                foreach ($file in $inventory.Keys) { if (!$shipped.Contains($file)) { Add-Remove $file $inventory[$file] } }
            } else { 'This TwinPort has no inventory.json: files the new version no longer ships stay in place.' }
            Save-Prepared $id $Current $release.Version $(if ($last) { $last.Id } else { '' })
            "TwinPort $($release.Version) is ready: TwinPort restarts to install it."
        } catch {
            if (!(Test-Path -LiteralPath $journal)) { Remove-Aside $dir }
            throw
        }
    }
} catch {
    if ($Apply) { try { [IO.File]::WriteAllText((Join-Path $updates 'apply.log'), $_.Exception.Message) } catch { } }
    throw
} finally {
    if ($restart) {  # the TwinPort.exe that is there now, new or old: it finishes or reports what is left
        $exe = Get-Full 'TwinPort.exe'
        $start = @{ FilePath = $exe; WorkingDirectory = [WildcardPattern]::Escape($target) }
        if ($Then) { $start.ArgumentList = $Then }
        try { Start-Process @start } catch { }
    }
}
