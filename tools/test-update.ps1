# Off-game test of package\update.ps1: a fake installed TwinPort 1.0.0, fake GitHub answers and ZIPs (good,
# tampered, malicious), prepare + apply, rollbacks, failures, and a process cut at every point of a change
# followed by recovery through updates\engine, as TwinPort.exe does at start.
# Usage: pwsh -NoProfile -File tools/test-update.ps1 [-Shell powershell.exe]
# Needs no running VODKA or TwinPort (update.ps1 refuses to change TwinPort while they run).
param([string]$Shell = 'pwsh.exe', [string]$Work = (Join-Path ([IO.Path]::GetTempPath()) 'twinport-update-test'))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$package = Join-Path $PSScriptRoot '..\package'
$failed = 0
function Check($Name, $Ok) {
    if ($Ok) { Write-Output "ok   $Name" } else { Write-Output "FAIL $Name"; Write-Output ("     " + ($script:out -replace "\s+", " ").Trim()); $script:failed++ }
}
function Sha($Text) { [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($Text))).Replace('-', '') }
function New-Files { New-Object Collections.Specialized.OrderedDictionary ([StringComparer]::Ordinal) }  # [ordered] ignores case

# A TwinPort package as name -> text, "TwinPort/" prefix included, inventory.json last.
function New-Package($Version, $Exe, $PayloadVersion, $Payload, $Extra = @{}, $Tail = '') {
    $files = New-Files
    $files['TwinPort/TwinPort.exe'] = $Exe
    $files['TwinPort/README.txt'] = "TwinPort $Version"
    $files['TwinPort/versions.json'] = (@{ ('AB' * 32) = $PayloadVersion } | ConvertTo-Json)
    $files['TwinPort/lang/en.ini'] = "[launcher]`nversion=$Version"
    $files['TwinPort/licenses/rust/crate-1.0/LICENSE'] = 'MIT'
    $files['TwinPort/payload/runtimes.json'] = '{}'
    foreach ($script in 'common.ps1', 'status.ps1', 'switch-mode.ps1', 'update.ps1') {
        $files["TwinPort/app/$script"] = (Get-Content -Raw -LiteralPath (Join-Path $package $script)) + $Tail
    }
    $hashes = [ordered]@{ 'shader-replace/a.bin' = ('0' * 64) }  # fetched from VODKA, never shipped
    foreach ($name in $Payload.Keys) { $files["TwinPort/payload/$PayloadVersion/$name"] = $Payload[$name]; $hashes[$name] = Sha $Payload[$name] }
    $files["TwinPort/payload/$PayloadVersion/hashes.json"] = $hashes | ConvertTo-Json
    foreach ($name in $Extra.Keys) { $files[$name] = $Extra[$name] }
    Set-Inventory $files
    $files
}
function Set-Inventory($Files) {
    $inventory = New-Files
    foreach ($name in @($Files.Keys)) { if ($name.StartsWith('TwinPort/') -and $name -cne 'TwinPort/inventory.json') { $inventory[$name.Substring(9)] = Sha $Files[$name] } }
    $Files['TwinPort/inventory.json'] = $inventory | ConvertTo-Json
}
function Write-Zip($Path, $Files) {
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path }
    $zip = [IO.Compression.ZipFile]::Open($Path, 'Create')
    try {
        foreach ($name in $Files.Keys) {
            $writer = New-Object IO.StreamWriter($zip.CreateEntry($name).Open())
            $writer.Write($Files[$name]); $writer.Dispose()
        }
    } finally { $zip.Dispose() }
}
function Write-Api($Version, $Zip, [string]$Url, [string]$Digest, [long]$Size) {
    $name = Split-Path -Leaf $Zip
    if (!$Url) { $Url = "https://github.com/tadikwa/twinport/releases/download/v$Version/$name" }
    if (!$Digest) { $Digest = 'sha256:' + (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash.ToLowerInvariant() }
    if (!$Size) { $Size = (Get-Item -LiteralPath $Zip).Length }
    @{ tag_name = "v$Version"; draft = $false; prerelease = $false
       assets = @(@{ name = $name; browser_download_url = $Url; digest = $Digest; size = $Size }) } |
        ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $api
}
function Publish($Version, $Files) {
    $zip = Join-Path $mirror "TwinPort-$Version-win64.zip"
    Write-Zip $zip $Files
    Write-Api $Version $zip
}
# The installed folder as path -> SHA-256, updates\ left out.
function Get-State {
    $state = @{}
    foreach ($file in Get-ChildItem -LiteralPath $installed -Recurse -File -Force) {
        $relative = $file.FullName.Substring($installed.Length + 1)
        if ($relative -notlike 'updates\*') { $state[$relative] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash }
    }
    $state
}
function Same($A, $B) {
    if ($A.Count -ne $B.Count) { return $false }
    foreach ($key in $A.Keys) { if ($B[$key] -ne $A[$key]) { return $false } }
    $true
}
# After a cut: TwinPort can start and recover, and every file is whole, from 1.0.0 or from 2.0.0.
function Test-Whole {
    foreach ($needed in 'TwinPort.exe', 'app\update.ps1', 'app\common.ps1') { if (!(Test-Path -LiteralPath (Join-Path $installed $needed))) { return $false } }
    $now = Get-State
    foreach ($key in @($now.Keys) + @($state1.Keys) + @($state2.Keys)) { if (@($state1[$key], $state2[$key]) -notcontains $now[$key]) { return $false } }
    $true
}
function Run([string[]]$Arguments, [switch]$Engine) {
    $script = if ($Engine) { Join-Path $installed 'updates\engine\update.ps1' } else { Join-Path $installed 'app\update.ps1' }
    $ErrorActionPreference = 'Continue'  # Windows PowerShell 5.1 as host turns the engine's stderr into a stop
    $script:out = & $Shell -NoProfile -ExecutionPolicy Bypass -File $script @Arguments 2>&1 | Out-String
    $LASTEXITCODE
}
function Prepare($Current = '1.0.0') { $code = Run '-Install', '-Current', $Current, '-Api', $api, '-Mirror', $mirror; $script:prepared = $out; $code }
function Apply { Run '-Apply' -Engine }
function Recover { Run '-Recover' -Engine:(Test-Path -LiteralPath (Join-Path $installed 'updates\engine\update.ps1')) }
function Back($Current, $Expect) { ((Run '-Rollback', '-Current', $Current) -eq 0) -and ((Apply) -eq 0) -and (Same $Expect (Get-State)) }
function Cut($Label, [scriptblock]$Action) {
    $env:TWINPORT_TEST_CUT = $Label
    try { & $Action } finally { Remove-Item Env:TWINPORT_TEST_CUT }
}
$env:TWINPORT_TEST_IGNORE_RUNNING = '1'  # a game played meanwhile (another test copy) does not matter here
$journal = { Test-Path -LiteralPath (Join-Path $installed 'updates\transaction.json') }

if (Test-Path -LiteralPath $Work) { Remove-Item -LiteralPath $Work -Recurse -Force }
$mirror = (New-Item -ItemType Directory -Path (Join-Path $Work 'mirror')).FullName
$installed = (New-Item -ItemType Directory -Path (Join-Path $Work 'TwinPort')).FullName
[IO.File]::WriteAllText((Join-Path $installed 'twinport-test-bench.txt'), 'test hooks on')  # update.ps1 honours TWINPORT_TEST_* only here
$elsewhere = (New-Item -ItemType Directory -Path (Join-Path $Work 'elsewhere')).FullName
$api = Join-Path $Work 'latest.json'

# Version 1.0.0 installed, with the player's settings around it and two shipped files the player changed.
$v1 = New-Package '1.0.0' 'exe one' '0.9.0' ([ordered]@{ 'vodka-coop.exe' = 'runner one'; 'shvi/plugins/story_probe.asi' = 'plugin one' }) `
    @{ 'TwinPort/licenses/old/LICENSE' = 'old'; 'TwinPort/lang/it.ini' = '[launcher]' }
foreach ($name in $v1.Keys) {
    $path = Join-Path $installed $name.Substring(9)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
    [IO.File]::WriteAllText($path, $v1[$name])
}
$user = @{ 'language.txt' = 'fr'; 'launcher-mode.txt' = 'coop'; 'launcher-play.txt' = 'direct'; 'coop-input.cfg' = 'p2=pad'
           'local-settings.json' = '{"vodka":"D:\\Games"}'; 'remote-host\pair.json' = '{}'
           'payload\0.9.0\coop-external-mods.txt' = 'D:\Games\mods'; 'payload\0.9.0\shvi\shvi.log' = 'log'
           'README.txt' = 'my notes'; 'lang\it.ini' = '[launcher] mine' }
foreach ($name in $user.Keys) {
    $path = Join-Path $installed $name
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
    [IO.File]::WriteAllText($path, $user[$name])
}
$state1 = Get-State

# Version 2.0.0: new TwinPort.exe and scripts, a new payload folder, a new language; the old payload,
# licenses/old and lang/it.ini are no longer shipped.
$v2 = New-Package '2.0.0' 'exe two' '0.8.2' ([ordered]@{ 'vodka-coop.exe' = 'runner two'; 'shvi/plugins/story_probe.asi' = 'plugin two' }) `
    @{ 'TwinPort/lang/fr.ini' = '[launcher]' } "`n# 2.0.0"
Publish '2.0.0' $v2

# Check
Check 'check finds 2.0.0' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', $api) -eq 0 -and $out -match 'update=2\.0\.0')
Check 'check: none when up to date' ((Run '-Check', '-Current', '2.0.0', '-Api', $api) -eq 0 -and $out -match 'update=none')
Check 'check: 2.0.0-rc2 < 2.0.0' ((Run '-Check', '-Force', '-Current', '2.0.0-rc2', '-Api', $api) -eq 0 -and $out -match 'update=2\.0\.0')
Check 'check: unknown offline' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', 'https://127.0.0.1:9/none') -eq 0 -and $out -match 'update=unknown')
[IO.File]::WriteAllText((Join-Path $installed 'update-check.txt'), 'off')
Check 'check: off asks nobody' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', $api) -eq 0 -and $out -match 'update=off')
Remove-Item -LiteralPath (Join-Path $installed 'update-check.txt')
if (Test-Path -LiteralPath (Join-Path $installed 'updates')) { Remove-Item -LiteralPath (Join-Path $installed 'updates') -Recurse -Force }
Check 'apply: nothing prepared' ((Run '-Apply') -ne 0 -and $out -match 'Nothing prepared')
Check 'recover: nothing to do' ((Run '-Recover') -eq 0 -and $out -match 'Nothing to recover')

# Refusals while preparing: nothing may change, nothing is left in updates\.
function Test-Refused($Name, $Pattern) {
    $code = Prepare
    $left = @(Get-ChildItem -LiteralPath (Join-Path $installed 'updates') -Force -ErrorAction SilentlyContinue | Where-Object { $_.Name -notin 'check.json', 'engine', 'trash' })
    Check "refused: $Name" ($code -ne 0 -and (!$Pattern -or $out -match $Pattern) -and (Same $state1 (Get-State)) -and !$left.Count -and
                           !(Test-Path -LiteralPath (Join-Path $Work 'evil.txt')) -and !(Test-Path 'C:\evil.txt'))
}
Check 'refused: unofficial API without a mirror' ((Run '-Install', '-Current', '1.0.0', '-Api', $api) -ne 0 -and $out -match 'official' -and (Same $state1 (Get-State)))
Check 'refused: no installed version' ((Run '-Install', '-Api', $api, '-Mirror', $mirror) -ne 0 -and (Same $state1 (Get-State)))
$zip2 = Join-Path $mirror 'TwinPort-2.0.0-win64.zip'
$cases = [ordered]@{
    'download not from the TwinPort releases' = @{ Url = 'https://example.com/TwinPort-2.0.0-win64.zip' }
    'SHA-256 different from GitHub''s' = @{ Digest = 'sha256:' + ('ab' * 32) }
    'no SHA-256 from GitHub' = @{ Digest = 'md5:00' }
}
foreach ($case in $cases.Keys) {
    Write-Api '2.0.0' $zip2 @($cases[$case].Url)[0] @($cases[$case].Digest)[0]
    Test-Refused $case
}
Write-Api '2.0.0' $zip2 -Size ((Get-Item -LiteralPath $zip2).Length - 10)
Test-Refused 'download larger than announced' 'larger than GitHub'
$evil = [ordered]@{
    '..\ (zip slip)' = @{ 'TwinPort/../evil.txt' = 'x' }
    'absolute path' = @{ 'C:/evil.txt' = 'x' }
    'outside TwinPort/' = @{ 'evil.txt' = 'x' }
    'backslash' = @{ 'TwinPort\..\evil.txt' = 'x' }
    'ADS colon' = @{ 'TwinPort/app/update.ps1:evil' = 'x' }
    'device name' = @{ 'TwinPort/licenses/CON' = 'x' }
    'trailing dot' = @{ 'TwinPort/licenses/a./b' = 'x' }
    'user setting' = @{ 'TwinPort/language.txt' = 'en' }
    'external mods choice' = @{ 'TwinPort/payload/0.8.2/coop-external-mods.txt' = 'C:\evil' }
    'shader replacement' = @{ 'TwinPort/payload/0.8.2/shader-replace/a.bin' = 'x' }
    'case-insensitive duplicate' = @{ 'TwinPort/lang/EN.ini' = 'x' }
    'a file and a folder on one path' = @{ 'TwinPort/licenses/rust/crate-1.0/LICENSE/x' = 'x' }
    'payload file outside hashes.json' = @{ 'TwinPort/payload/0.8.2/extra.dll' = 'x' }
    'payload different from hashes.json' = @{ 'TwinPort/payload/0.8.2/vodka-coop.exe' = 'tampered' }
    'bad hashes.json path' = @{ 'TwinPort/payload/0.8.2/hashes.json' = (@{ '../evil.txt' = ('0' * 64) } | ConvertTo-Json) }
    'bad versions.json' = @{ 'TwinPort/versions.json' = '{"x":"0.8.2"}' }
    'versions.json naming a missing payload' = @{ 'TwinPort/versions.json' = (@{ ('AB' * 32) = '0.9.9' } | ConvertTo-Json) }
}
foreach ($case in $evil.Keys) {
    $files = New-Files
    foreach ($name in $v2.Keys) { $files[$name] = $v2[$name] }
    foreach ($name in $evil[$case].Keys) { $files[$name] = $evil[$case][$name] }
    Set-Inventory $files  # each case is refused for its own reason, not for its inventory
    Publish '2.0.0' $files
    Test-Refused $case
}
$files = New-Files
foreach ($name in $v2.Keys) { $files[$name] = $v2[$name] }
$files['TwinPort/lang/en.ini'] = 'tampered'
Publish '2.0.0' $files
Test-Refused 'file different from inventory.json' 'inventory'
$files['TwinPort/lang/en.ini'] = $v2['TwinPort/lang/en.ini']
$files.Remove('TwinPort/inventory.json')
Publish '2.0.0' $files
Test-Refused 'no inventory.json in the update' 'inventory'
Publish '2.0.0' $v2

# Unsafe places in the installed TwinPort.
$folder = New-Item -ItemType Directory -Path (Join-Path $installed 'lang\fr.ini')
Test-Refused 'a folder where 2.0.0 puts a file'
Remove-Item -LiteralPath $folder.FullName
if (Test-Path -LiteralPath (Join-Path $installed 'updates')) { Remove-Item -LiteralPath (Join-Path $installed 'updates') -Recurse -Force }
$link = New-Item -ItemType Junction -Path (Join-Path $installed 'updates') -Target $elsewhere
Check 'refused: updates\ is a junction' ((Prepare) -ne 0 -and (Same $state1 (Get-State)) -and !@(Get-ChildItem -LiteralPath $elsewhere -Force).Count)
[IO.Directory]::Delete($link.FullName)
$link = New-Item -ItemType Junction -Path (Join-Path $installed 'payload\0.8.2') -Target $elsewhere
Test-Refused 'payload folder is a junction'
Check 'nothing written through the junction' (!@(Get-ChildItem -LiteralPath $elsewhere -Force).Count)
[IO.Directory]::Delete($link.FullName)

# Never older, even forced.
$old = New-Package '0.9.0' 'exe old' '0.9.0' ([ordered]@{ 'vodka-coop.exe' = 'runner old' })
Publish '0.9.0' $old
Check 'never older, even with -Force' ((Run '-Install', '-Force', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror) -eq 0 -and $out -match 'up to date' -and !(& $journal) -and (Same $state1 (Get-State)))
Publish '2.0.0' $v2

# Prepare changes nothing in TwinPort; recovery then simply drops the prepared change.
Check 'prepare 2.0.0' ((Prepare) -eq 0 -and $out -match '2\.0\.0 is ready')
Check 'prepare changes nothing' ((Same $state1 (Get-State)) -and (& $journal) -and (Test-Path -LiteralPath (Join-Path $installed 'updates\engine\update.ps1')))
Check 'a second prepare waits for the first' ((Prepare) -ne 0 -and $out -match 'finished first')
Check 'recover drops a prepared change' ((Recover) -eq 0 -and (Same $state1 (Get-State)) -and !(& $journal))

# A file in use halfway: everything is put back, apply.log says why.
$lock = [IO.File]::Open((Join-Path $installed 'payload\0.9.0\vodka-coop.exe'), 'Open', 'Read', 'Read')
try { [void](Prepare); $code = Apply } finally { $lock.Dispose() }
Check 'file in use halfway: 1.0.0 put back whole' ($code -ne 0 -and $out -match 'unchanged' -and (Same $state1 (Get-State)) -and !(& $journal) -and
                                                  (Test-Path -LiteralPath (Join-Path $installed 'updates\apply.log')))

# The real install.
$code = Prepare
$notes = $prepared
$code = $code + (Apply)
$state2 = Get-State
Check 'install 2.0.0' ($code -eq 0 -and $out -match '2\.0\.0 is installed')
Check 'new files in place' ($state2['TwinPort.exe'] -eq (Sha 'exe two') -and $state2['payload\0.8.2\vodka-coop.exe'] -eq (Sha 'runner two') -and
                            $state2.ContainsKey('lang\fr.ini') -and $state2['app\update.ps1'] -eq (Sha $v2['TwinPort/app/update.ps1']))
Check 'unchanged obsolete files removed' (!$state2.ContainsKey('licenses\old\LICENSE') -and !$state2.ContainsKey('payload\0.9.0\vodka-coop.exe') -and
                                          !(Test-Path -LiteralPath (Join-Path $installed 'payload\0.9.0\shvi\plugins')) -and !(Test-Path -LiteralPath (Join-Path $installed 'licenses\old')))
Check 'obsolete file changed by the player kept' ($state2['lang\it.ini'] -eq (Sha '[launcher] mine') -and $notes -match 'Kept, changed by you: lang/it\.ini')
# One copy per prepared change, never overwritten: earlier prepares above left theirs too.
$keptCopies = @(Get-ChildItem -LiteralPath (Join-Path $installed 'updates\kept\1.0.0') -Recurse -File -ErrorAction SilentlyContinue)
Check 'replaced file changed by the player copied to updates\kept\1.0.0\<change>' ($keptCopies.Count -ge 1 -and !($keptCopies | Where-Object { $_.Name -cne 'README.txt' -or (Get-Content -Raw -LiteralPath $_.FullName) -cne 'my notes' }) -and $state2['README.txt'] -eq (Sha 'TwinPort 2.0.0'))
$userKept = $true; foreach ($name in $user.Keys) { if ($name -notin 'README.txt' -and $state2[$name] -ne $state1[$name]) { $userKept = $false } }
Check 'player settings untouched, payload folder with their files kept' $userKept
Check 'inventory.json is never taken for a player change' (!($keptCopies | Where-Object Name -eq 'inventory.json') -and $notes -notmatch 'inventory\.json')
$left = @(Get-ChildItem -LiteralPath (Join-Path $installed 'updates') -Name | Where-Object { $_ -notin 'last.json', 'check.json', 'engine', 'kept', 'apply.log' })
Check 'only the last change is kept in updates\' ($left.Count -eq 1 -and $left[0] -like 'txn-*' -and !(Test-Path -LiteralPath (Join-Path $installed "updates\$($left[0])\staging")))
Check 'check names the previous version' ((Run '-Check', '-Current', '2.0.0', '-Api', $api) -eq 0 -and $out -match 'previous=1\.0\.0')
Check 'check: no previous for another version' ((Run '-Check', '-Current', '1.0.0', '-Api', $api) -eq 0 -and $out -notmatch 'previous=')

# Rollback: 1.0.0 back exactly, the files 2.0.0 added gone; refused for a version it does not belong to.
Check 'rollback refused without -Current' ((Run '-Rollback') -ne 0 -and (Same $state2 (Get-State)))
Check 'rollback refused for another version' ((Run '-Rollback', '-Current', '1.0.0') -ne 0 -and $out -match 'belongs to' -and (Same $state2 (Get-State)))
Check 'rollback to 1.0.0' (Back '2.0.0' $state1)
Check 'rollback of the rollback gives 2.0.0' (Back '1.0.0' $state2)
Check 'and back to 1.0.0' (Back '2.0.0' $state1)

# A cut (power cut, crash) at every point of a change: TwinPort stays whole, recovery gives 1.0.0 before the
# commit and 2.0.0 after it.
Cut 'before-journal' { $script:code = Prepare }
Check 'cut before the journal: nothing to undo' ($code -eq 70 -and !(& $journal) -and (Same $state1 (Get-State)) -and (Recover) -eq 0)
[void](Prepare)
$count = @((Get-Content -Raw -LiteralPath (Join-Path $installed 'updates\transaction.json') | ConvertFrom-Json).Files).Count
Check 'a leftover change folder is cleared' (@(Get-ChildItem -LiteralPath (Join-Path $installed 'updates') -Directory -Filter 'txn-*').Count -eq 2)
[void](Recover)
$labels = @(0..($count - 1) | ForEach-Object { "step$_" }) + 'before-commit', 'after-commit', 'cleanup'
foreach ($label in $labels) {
    [void](Prepare)
    Cut $label { $script:code = Apply }
    $whole = Test-Whole
    $expect = if ($label -in 'after-commit', 'cleanup') { $state2 } else { $state1 }
    $recovered = (Recover) -eq 0 -and (Same $expect (Get-State)) -and !(& $journal)
    Check "cut at $label`: whole, recovered" ($code -eq 70 -and $whole -and $recovered)
    if ($label -in 'after-commit', 'cleanup') { Check '  rollback after it' (Back '2.0.0' $state1) }
}

# A cut during recovery itself, then recovery again.
[void](Prepare)
Cut 'step3' { [void](Apply) }
Cut 'undo1' { $script:code = Recover }
Check 'cut while undoing: whole, recovered next time' ($code -eq 70 -and (Test-Whole) -and (& $journal) -and (Recover) -eq 0 -and (Same $state1 (Get-State)))

# Recovery that cannot prove the old files: the journal stays (Play blocked), and a later start finishes it.
$journalPath = Join-Path $installed 'updates\transaction.json'
[void](Prepare)
Cut 'step2' { [void](Apply) }
$text = [IO.File]::ReadAllBytes($journalPath)
[IO.File]::WriteAllBytes($journalPath, $text[0..[int]($text.Length / 2)])
Check 'truncated journal: refused, journal kept' ((Recover) -ne 0 -and (& $journal) -and (Test-Whole))
[IO.File]::WriteAllBytes($journalPath, $text)
Check '  recovered once the journal is whole' ((Recover) -eq 0 -and (Same $state1 (Get-State)))

[void](Prepare)
Cut 'step2' { [void](Apply) }
$record = Get-Content -Raw -LiteralPath $journalPath | ConvertFrom-Json
$backup = Join-Path $installed "updates\txn-$($record.Id)\backup\TwinPort.exe"
Move-Item -LiteralPath $backup -Destination (Join-Path $Work 'saved.exe')
Check 'missing backup: refused, journal kept' ((Recover) -ne 0 -and $out -match 'Play stays blocked' -and (& $journal) -and (Test-Whole))
Move-Item -LiteralPath (Join-Path $Work 'saved.exe') -Destination $backup
Check '  recovered once the backup is back' ((Recover) -eq 0 -and (Same $state1 (Get-State)))

[void](Prepare)
Cut 'step2' { [void](Apply) }
$lock = [IO.File]::Open((Join-Path $installed 'TwinPort.exe'), 'Open', 'Read', 'Read')
try { $code = Recover } finally { $lock.Dispose() }
Check 'file in use during recovery: refused, journal kept' ($code -ne 0 -and (& $journal) -and (Test-Whole))
Check '  recovered once it is free' ((Recover) -eq 0 -and (Same $state1 (Get-State)))

# TwinPort.exe runs its own recovery: here it is a real program, running while it is replaced.
$running = $null
try {
    [void](Prepare)
    Cut 'step1' { [void](Apply) }
    $exePath = Join-Path $installed 'TwinPort.exe'
    $record = Get-Content -Raw -LiteralPath $journalPath | ConvertFrom-Json
    # The new version's exe becomes a program that runs; the journal's two copies name its hash.
    [IO.File]::Delete($exePath); [IO.File]::Copy("$env:SystemRoot\System32\PING.EXE", $exePath)
    $text = [IO.File]::ReadAllText($journalPath).Replace((Sha 'exe two'), (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash)
    foreach ($path in $journalPath, (Join-Path $installed "updates\txn-$($record.Id)\last.json")) { [IO.File]::WriteAllText($path, $text) }
    $info = New-Object Diagnostics.ProcessStartInfo $exePath, '-n 120 127.0.0.1'
    $info.UseShellExecute = $false; $info.CreateNoWindow = $true; $info.RedirectStandardOutput = $true
    $running = [Diagnostics.Process]::Start($info)
    $code = Recover
    Check 'recovery started by the running TwinPort.exe: 1.0.0 back' (!$running.HasExited -and $code -eq 0 -and (Same $state1 (Get-State)) -and !(& $journal))
} finally { if ($running) { $running.Kill(); $running.WaitForExit() } }

[void](Prepare)
Cut 'step2' { [void](Apply) }
[IO.File]::WriteAllText($journalPath, ((Get-Content -Raw -LiteralPath $journalPath) -replace '"app/', '"../'))
Check 'journal naming a path outside TwinPort: refused' ((Recover) -ne 0 -and (Test-Whole) -and !(Test-Path -LiteralPath (Join-Path $Work 'app')))
[IO.File]::WriteAllText($journalPath, ((Get-Content -Raw -LiteralPath $journalPath) -replace '"\.\./', '"app/'))
Check '  recovered once the journal is right' ((Recover) -eq 0 -and (Same $state1 (Get-State)))

# After the commit, a failed cleanup never undoes the change and never blocks Play; an unreadable last.json never
# turns a committed change into an undo, nor an unfinished one into a finish.
function Fail($Label, [scriptblock]$Action) {
    $env:TWINPORT_TEST_FAIL = $Label
    try { & $Action } finally { Remove-Item Env:TWINPORT_TEST_FAIL }
}
$lastPath = Join-Path $installed 'updates\last.json'
function Get-LastId { (Get-Content -Raw -LiteralPath $lastPath | ConvertFrom-Json).Id }
function Locked([scriptblock]$Action) {
    $lock = [IO.File]::Open($lastPath, 'Open', 'Read', 'None')
    try { & $Action } finally { $lock.Dispose() }
}

[void](Prepare)
Fail 'cleanup' { $script:code = Apply }
$staging = Join-Path $installed "updates\txn-$(Get-LastId)\staging"
Check 'cleanup fails after the commit: installed, not undone, Play free' ($code -eq 0 -and (Same $state2 (Get-State)) -and !(& $journal) -and
                                                                         $out -match 'removes them later' -and (Test-Path -LiteralPath $staging))
Check '  rollback after it' (Back '2.0.0' $state1)
Check '  the leftover is gone after that change' (!(Test-Path -LiteralPath $staging))

[void](Prepare)
Cut 'after-commit' { [void](Apply) }
Fail 'cleanup' { $script:code = Recover }
Check 'cut after the commit, cleanup fails at the restart: installed, Play free' ($code -eq 0 -and (Same $state2 (Get-State)) -and !(& $journal))
Check '  rollback after it' (Back '2.0.0' $state1)

[void](Prepare)
Cut 'step2' { [void](Apply) }
$undone = Join-Path $installed "updates\txn-$((Get-Content -Raw -LiteralPath $journalPath | ConvertFrom-Json).Id)"
Fail 'undo-cleanup' { $script:code = Recover }
Check 'cleanup fails after an undo: 1.0.0 back, Play free' ($code -eq 0 -and (Same $state1 (Get-State)) -and !(& $journal) -and (Test-Path -LiteralPath $undone))
[void](Prepare)
Check '  the leftover is gone at the next change' (!(Test-Path -LiteralPath $undone))

Cut 'after-commit' { [void](Apply) }
Locked { $script:code = Recover }
Check 'locked receipt after commit: unchanged, recovery pending' ($code -ne 0 -and (Same $state2 (Get-State)) -and (& $journal))
Check '  after unlock: finish without undo' ((Recover) -eq 0 -and (Same $state2 (Get-State)) -and !(& $journal))
Check '  rollback after it' (Back '2.0.0' $state1)

[void](Prepare)
Cut 'step2' { [void](Apply) }
Locked { $script:code = Recover }
Check 'locked receipt before commit: whole files, recovery pending' ($code -ne 0 -and (Test-Whole) -and (& $journal))
Check '  after unlock: undo' ((Recover) -eq 0 -and (Same $state1 (Get-State)) -and !(& $journal))

[void](Prepare)
Cut 'after-commit' { [void](Apply) }
$lock = [IO.File]::Open($journalPath, 'Open', 'Read', 'Read')
try { $code = Recover } finally { $lock.Dispose() }
Check 'journal readable but cannot be removed: committed, cleanup pending' ($code -ne 0 -and (Same $state2 (Get-State)) -and (& $journal))
Check '  after unlock: cleanup and rollback' ((Recover) -eq 0 -and !(& $journal) -and (Back '2.0.0' $state1))

[void](Prepare)
Cut 'cleanup' { $script:code = Apply }
$code2 = Recover
Check 'cut during the cleanup, restart: installed, nothing to recover' ($code -eq 70 -and $code2 -eq 0 -and (Same $state2 (Get-State)) -and !(& $journal))
Check '  rollback after it' (Back '2.0.0' $state1)

# TwinPort.exe that stays open is waited for 30 seconds, then nothing changes; one that closes meanwhile, or is already gone, lets the update go on.
[void](Prepare)
$window = Start-Process $Shell -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 300' -WindowStyle Hidden -PassThru
try { $code = Run '-Apply', '-WaitPid', $window.Id -Engine } finally { $window.Kill() }
Check 'TwinPort still open: refused, nothing changed' ($code -ne 0 -and $out -match 'did not close' -and (Same $state1 (Get-State)))  # still prepared, for the next try
$window = Start-Process $Shell -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 5' -WindowStyle Hidden -PassThru
Check 'TwinPort closes meanwhile: installed' ((Run '-Apply', '-WaitPid', $window.Id -Engine) -eq 0 -and $window.HasExited -and (Same $state2 (Get-State)))
Check '  rollback after it' (Back '2.0.0' $state1)
[void](Prepare)
Check 'TwinPort already gone: installed' ((Run '-Apply', '-WaitPid', $window.Id -Engine) -eq 0 -and (Same $state2 (Get-State)))
Check '  rollback after it' (Back '2.0.0' $state1)

# Outside a bench install the TWINPORT_TEST_* variables do nothing: a stray variable never cuts or unguards a real update.
if (@(Get-Process -Name 'vodka-coop', 'vodka', 'vodka-launcher', 'TwinPortClient' -ErrorAction SilentlyContinue).Count) {
    Write-Output 'skip no bench marker: a game or Remote client runs, update.ps1 would rightly refuse'
} else {
    $marker = Join-Path $installed 'twinport-test-bench.txt'
    Remove-Item -LiteralPath $marker
    try { $code = Prepare; Cut 'step1' { $script:code = $code + (Apply) } } finally { [IO.File]::WriteAllText($marker, 'test hooks on') }
    Check 'no bench marker: test hooks ignored, update finished' ($code -eq 0 -and (Same $state2 (Get-State)) -and !(& $journal))
    Check '  rollback after it' (Back '2.0.0' $state1)
}

# A damaged last.json loses the rollback, never the next update.
Check 'an update leaves last.json' (Test-Path -LiteralPath $lastPath)
[IO.File]::WriteAllText($lastPath, '{')
Check 'damaged last.json: the next update installs' ((Prepare) -eq 0 -and (Apply) -eq 0 -and (Same $state2 (Get-State)))
Check '  rollback after it' (Back '2.0.0' $state1)

# A TwinPort without inventory.json: the update installs, nothing is removed as obsolete.
Remove-Item -LiteralPath (Join-Path $installed 'inventory.json')
$code = (Prepare) + (Apply)
$state = Get-State
Check 'no inventory: installed, obsolete files left' ($code -eq 0 -and $prepared -match 'no inventory\.json' -and $state['TwinPort.exe'] -eq (Sha 'exe two') -and
                                                      $state.ContainsKey('licenses\old\LICENSE') -and $state.ContainsKey('payload\0.9.0\vodka-coop.exe'))

Remove-Item -LiteralPath $Work -Recurse -Force
if ($failed) { Write-Output "$failed check(s) failed"; exit 1 }
Write-Output 'OK: update.ps1'
