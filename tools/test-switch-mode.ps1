# Off-game test of switch-mode.ps1 -Direct (Direct Play): a fake VODKA folder with a portable config and a
# fake vodka-launcher.exe that writes its arguments. Nothing of a real VODKA installation is read or written.
# Usage: pwsh -File tools\test-switch-mode.ps1   (exit 0 when every case passes)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$root = Join-Path ([IO.Path]::GetTempPath()) ("twinport-switch-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
$vodka = Join-Path $root 'vodka'
$pkg = Join-Path $vodka 'TwinPort'
$failed = 0
function Check($Name, $Ok) { if ($Ok) { "ok   $Name" } else { "FAIL $Name (out: $($r.Out) | args: $($r.Args))"; $script:failed++ } }
try {
    [void](New-Item -ItemType Directory -Force (Join-Path $pkg 'app'), (Join-Path $root 'game'))
    Copy-Item (Join-Path $repo 'package\*.ps1') (Join-Path $pkg 'app')
    Set-Content (Join-Path $vodka 'vodka.exe') 'not a game'
    Set-Content (Join-Path $vodka 'vodka-portable.txt') ''
    $config = Join-Path $vodka 'launcher-config.json'
    $solo = Join-Path $vodka 'vodka.exe'
    @{ paths = @{ larpExe = $solo; gameDir = (Join-Path $root 'game') }; launch = @{ disableNativeMods = $false } } |
        ConvertTo-Json | Set-Content $config
    # The fake launcher appends its arguments to args.txt; with --stay it waits 20 s (an open VODKA launcher).
    $src = Join-Path $root 'fake.cs'
    Set-Content $src @'
using System; using System.IO; using System.Threading;
class P { static void Main(string[] a) {
    File.AppendAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "args.txt"), "[" + string.Join(" ", a) + "]\n");
    if (a.Length > 0 && a[0] == "--stay") Thread.Sleep(20000);
} }
'@
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /out:"$vodka\vodka-launcher.exe" $src | Out-Null
    if ($LASTEXITCODE) { throw 'csc failed' }
    $argsFile = Join-Path $vodka 'args.txt'
    $keep = 0  # the fake launcher left open on purpose
    function Run([switch]$Direct) {
        Remove-Item $argsFile -ErrorAction SilentlyContinue
        $out = & (Join-Path $pkg 'app\switch-mode.ps1') -Mode Solo -Vodka $vodka -Direct:$Direct
        Start-Sleep -Milliseconds 500  # a process just created has no Path yet
        for ($i = 0; $i -lt 100; $i++) {  # every fake started by the script has written and ended (10 s at most)
            if (!(Get-Process vodka-launcher -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$vodka\*" -and $_.Id -ne $keep })) { break }
            Start-Sleep -Milliseconds 100
        }
        [pscustomobject]@{ Out = ($out -join "`n"); Args = $(if (Test-Path $argsFile) { Get-Content -Raw $argsFile } else { '' }) }
    }
    $r = Run -Direct
    Check 'Direct starts vodka-launcher --play' ($r.Args -eq "[--play]`n")
    Check 'Direct says the game is starting' ($r.Out -match 'The game is starting')
    $r = Run
    Check 'classic starts vodka-launcher without argument' ($r.Args -eq "[]`n")
    Check 'classic says Click Play in VODKA' ($r.Out -match 'Click Play in VODKA')
    # The core runs once, to its end, before VODKA's window opens. (Above, a core that cannot run did not stop Play.)
    Check 'a core that cannot run is said' ($r.Out -match 'First run of the core skipped')
    Copy-Item (Join-Path $vodka 'vodka-launcher.exe') $solo -Force
    $r = Run
    Check 'the core runs once before the launcher' ($r.Args -eq "[--help]`n[]`n")
    Set-Content $solo 'not a game'
    # A VODKA launcher already open with the same core: Direct still sends --play (VODKA forwards it), classic stops there.
    Remove-Item $argsFile -ErrorAction SilentlyContinue
    $open = Start-Process (Join-Path $vodka 'vodka-launcher.exe') '--stay' -PassThru
    $keep = $open.Id
    for ($i = 0; $i -lt 100 -and !(Test-Path $argsFile); $i++) { Start-Sleep -Milliseconds 100 }
    try {
        $r = Run
        Check 'classic with an open launcher starts nothing' ($r.Args -eq '' -and $r.Out -match 'already selected')
        $r = Run -Direct
        Check 'Direct with an open launcher sends --play' ($r.Args -eq "[--play]`n" -and $r.Out -notmatch 'already selected')
    } finally { Stop-Process -Id $open.Id -ErrorAction SilentlyContinue }
    Check 'core left on Solo' ((Get-Content -Raw $config | ConvertFrom-Json).paths.larpExe -eq $solo)
} finally {
    Start-Sleep -Milliseconds 300
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
if ($failed) { "$failed failed"; exit 1 }
'all passed'
