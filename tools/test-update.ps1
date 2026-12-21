# Off-game test of package\update.ps1: a fake installed TwinPort, fake GitHub answers and ZIPs (good, tampered,
# malicious), an install, a rollback, a failure in the middle and a cut process followed by -Recover.
# Usage: pwsh -NoProfile -File tools/test-update.ps1 [-Shell powershell.exe]
param([string]$Shell = 'pwsh.exe', [string]$Work = (Join-Path ([IO.Path]::GetTempPath()) 'twinport-update-test'))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$package = Join-Path $PSScriptRoot '..\package'
$failed = 0
function Check($Name, $Ok) {
    if ($Ok) { Write-Output "ok   $Name" } else { Write-Output "FAIL $Name"; Write-Output ("     " + ($script:out -replace "\s+", " ").Trim()); $script:failed++ }
}
function Sha($Text) { [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($Text))).Replace('-', '') }

# A TwinPort package as name -> text, "TwinPort/" prefix included.
function New-Package($Version, $Exe, $Payload, $Extra = @{}) {
    $files = [ordered]@{
        'TwinPort/TwinPort.exe' = $Exe
        'TwinPort/README.txt' = "TwinPort $Version"
        'TwinPort/versions.json' = '{"x":"0.8.1"}'
        'TwinPort/lang/en.ini' = "[launcher]`nversion=$Version"
        'TwinPort/licenses/rust/crate-1.0/LICENSE' = 'MIT'
        'TwinPort/payload/runtimes.json' = '{}'
    }
    foreach ($script in 'common.ps1', 'status.ps1', 'switch-mode.ps1', 'update.ps1') {
        $files["TwinPort/app/$script"] = Get-Content -Raw -LiteralPath (Join-Path $package $script)
    }
    $hashes = [ordered]@{ 'shader-replace/a.bin' = ('0' * 64) }  # fetched from VODKA, never shipped
    foreach ($name in $Payload.Keys) { $files["TwinPort/payload/$Payload_ver/$name"] = $Payload[$name]; $hashes[$name] = Sha $Payload[$name] }
    $files["TwinPort/payload/$Payload_ver/hashes.json"] = $hashes | ConvertTo-Json
    foreach ($name in $Extra.Keys) { $files[$name] = $Extra[$name] }
    $files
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
function Write-Api($Version, $Zip, [string]$Url, [string]$Digest) {
    $name = Split-Path -Leaf $Zip
    if (!$Url) { $Url = "https://github.com/tadikwa/twinport/releases/download/v$Version/$name" }
    if (!$Digest) { $Digest = 'sha256:' + (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash.ToLowerInvariant() }
    @{ tag_name = "v$Version"; draft = $false; prerelease = $false
       assets = @(@{ name = $name; browser_download_url = $Url; digest = $Digest; size = (Get-Item -LiteralPath $Zip).Length }) } |
        ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $api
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
function Run([string[]]$Arguments) {
    $script:out = & $Shell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $installed 'app\update.ps1') @Arguments 2>&1 | Out-String
    $LASTEXITCODE
}

if (Test-Path -LiteralPath $Work) { Remove-Item -LiteralPath $Work -Recurse -Force }
$mirror = (New-Item -ItemType Directory -Path (Join-Path $Work 'mirror')).FullName
$installed = (New-Item -ItemType Directory -Path (Join-Path $Work 'TwinPort')).FullName
$api = Join-Path $Work 'latest.json'

# Version 1.0.0 installed, with the player's settings around it.
$Payload_ver = '0.8.1'
$v1 = New-Package '1.0.0' 'exe one' ([ordered]@{ 'vodka-coop.exe' = 'runner one'; 'shvi/plugins/story_probe.asi' = 'plugin one' })
foreach ($name in $v1.Keys) {
    $path = Join-Path $installed $name.Substring(9)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
    [IO.File]::WriteAllText($path, $v1[$name])
}
$user = @{ 'language.txt' = 'fr'; 'launcher-mode.txt' = 'coop'; 'launcher-play.txt' = 'direct'; 'coop-input.cfg' = 'p2=pad'
           'local-settings.json' = '{"vodka":"D:\\Games"}'; 'remote-host\pair.json' = '{}'
           'payload\0.8.1\coop-external-mods.txt' = 'D:\Games\mods'; 'payload\0.8.1\shvi\shvi.log' = 'log' }
foreach ($name in $user.Keys) {
    $path = Join-Path $installed $name
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
    [IO.File]::WriteAllText($path, $user[$name])
}
$state1 = Get-State

# Version 2.0.0: a new TwinPort.exe, a new payload folder and a new language.
$Payload_ver = '0.8.2'
$v2 = New-Package '2.0.0' 'exe two' ([ordered]@{ 'vodka-coop.exe' = 'runner two'; 'shvi/plugins/story_probe.asi' = 'plugin two' }) @{ 'TwinPort/lang/fr.ini' = '[launcher]' }
$zip2 = Join-Path $mirror 'TwinPort-2.0.0-win64.zip'
Write-Zip $zip2 $v2

# Check
Write-Api '2.0.0' $zip2
Check 'check finds 2.0.0' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', $api) -eq 0 -and $out -match 'update=2\.0\.0')
Check 'check: none when up to date' ((Run '-Check', '-Current', '2.0.0', '-Api', $api) -eq 0 -and $out -match 'update=none')
Check 'check: 2.0.0-rc2 < 2.0.0' ((Run '-Check', '-Force', '-Current', '2.0.0-rc2', '-Api', $api) -eq 0 -and $out -match 'update=2\.0\.0')
Check 'check: unknown offline' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', 'https://127.0.0.1:9/none') -eq 0 -and $out -match 'update=unknown')
[IO.File]::WriteAllText((Join-Path $installed 'update-check.txt'), 'off')
Check 'check: off asks nobody' ((Run '-Check', '-Force', '-Current', '1.0.0', '-Api', $api) -eq 0 -and $out -match 'update=off')
Remove-Item -LiteralPath (Join-Path $installed 'update-check.txt')
Remove-Item -LiteralPath (Join-Path $installed 'updates') -Recurse -Force

# Refusals: nothing may change.
$cases = [ordered]@{
    'download not from the TwinPort releases' = @{ Url = 'https://example.com/TwinPort-2.0.0-win64.zip' }
    'SHA-256 different from GitHub''s' = @{ Digest = 'sha256:' + ('ab' * 32) }
    'no SHA-256 from GitHub' = @{ Digest = 'md5:00' }
}
foreach ($case in $cases.Keys) {
    Write-Api '2.0.0' $zip2 @($cases[$case].Url)[0] @($cases[$case].Digest)[0]
    Check "refused: $case" ((Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror) -ne 0 -and (Same $state1 (Get-State)))
}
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
    'payload file outside hashes.json' = @{ 'TwinPort/payload/0.8.2/extra.dll' = 'x' }
    'payload different from hashes.json' = @{ 'TwinPort/payload/0.8.2/vodka-coop.exe' = 'tampered' }
}
foreach ($case in $evil.Keys) {
    $files = New-Object Collections.Specialized.OrderedDictionary ([StringComparer]::Ordinal)  # [ordered] ignores case
    foreach ($name in $v2.Keys) { $files[$name] = $v2[$name] }
    foreach ($name in $evil[$case].Keys) { $files[$name] = $evil[$case][$name] }
    Write-Zip $zip2 $files
    Write-Api '2.0.0' $zip2
    $code = Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror
    Check "refused: $case" ($code -ne 0 -and (Same $state1 (Get-State)) -and !(Test-Path -LiteralPath (Join-Path $Work 'evil.txt')) -and !(Test-Path 'C:\evil.txt'))
}
Write-Zip $zip2 $v2
Write-Api '2.0.0' $zip2

# A file that cannot be replaced halfway: everything is put back.
$lockedPath = Join-Path $installed 'payload\0.8.1\vodka-coop.exe'
$v2files = @{}; foreach ($name in $v2.Keys) { $v2files[$name] = $v2[$name] }
$v2files['TwinPort/payload/0.8.1/vodka-coop.exe'] = 'runner one'  # 2.0.0 also ships the old payload this time
$v2files['TwinPort/payload/0.8.1/hashes.json'] = (@{ 'vodka-coop.exe' = (Sha 'runner one') } | ConvertTo-Json)
Write-Zip $zip2 $v2files
Write-Api '2.0.0' $zip2
$lock = [IO.File]::Open($lockedPath, 'Open', 'Read', 'Read')
try { $code = Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror } finally { $lock.Dispose() }
Check 'failure halfway: 1.0.0 put back whole' ($code -ne 0 -and $out -match 'unchanged' -and (Same $state1 (Get-State)) -and !(Test-Path (Join-Path $installed 'updates\transaction.json')))

# A cut process (power cut) halfway: the journal stays, -Recover puts 1.0.0 back.
$env:TWINPORT_TEST_CUT_AFTER = '4'
try { $code = Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror } finally { Remove-Item Env:TWINPORT_TEST_CUT_AFTER }
Check 'cut halfway leaves a journal' ($code -eq 70 -and (Test-Path (Join-Path $installed 'updates\transaction.json')) -and !(Same $state1 (Get-State)))
Check 'install refused until recovered' ((Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror) -ne 0)
Check 'recover puts 1.0.0 back' ((Run '-Recover') -eq 0 -and (Same $state1 (Get-State)) -and !(Test-Path (Join-Path $installed 'updates\transaction.json')))

# The real install.
Write-Zip $zip2 $v2
Write-Api '2.0.0' $zip2
$code = Run '-Install', '-Current', '1.0.0', '-Api', $api, '-Mirror', $mirror
$state2 = Get-State
Check 'install 2.0.0' ($code -eq 0 -and $out -match '2\.0\.0 is installed')
Check 'new files in place' ($state2['TwinPort.exe'] -eq (Sha 'exe two') -and $state2['payload\0.8.2\vodka-coop.exe'] -eq (Sha 'runner two') -and $state2.ContainsKey('lang\fr.ini'))
$userKept = $true; foreach ($name in $user.Keys) { if ($state2[$name] -ne $state1[$name]) { $userKept = $false } }
Check 'player settings untouched' $userKept
Check 'no staging, ZIP or journal left' (@(Get-ChildItem -LiteralPath (Join-Path $installed 'updates') -Name | Where-Object { $_ -notin 'last.json', 'backup-1.0.0', 'check.json', 'trash' }).Count -eq 0)
Check 'check names the previous version' ((Run '-Check', '-Current', '2.0.0', '-Api', $api) -eq 0 -and $out -match 'previous=1\.0\.0')

# Rollback: 1.0.0 back exactly, the files 2.0.0 added gone.
Check 'rollback to 1.0.0' ((Run '-Rollback') -eq 0 -and (Same $state1 (Get-State)))
Check 'rollback of the rollback gives 2.0.0' ((Run '-Rollback') -eq 0 -and (Same $state2 (Get-State)))

Remove-Item -LiteralPath $Work -Recurse -Force
if ($failed) { Write-Output "$failed check(s) failed"; exit 1 }
Write-Output 'OK: update.ps1'
