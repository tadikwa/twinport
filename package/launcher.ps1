function Read-VodkaConfig($Path) {
    [IO.File]::ReadAllText($Path) | ConvertFrom-Json
}

function Find-VodkaReference($Target, $Requested) {
    if (!$Requested) {
        $local = Join-Path $Target $LocalSettings
        if (Test-Path -LiteralPath $local -PathType Leaf) {
            $saved = (Read-VodkaConfig $local).vodkaDir
            if ($saved -and (Test-Path -LiteralPath ([IO.Path]::Combine($saved, 'vodka-launcher.exe')) -PathType Leaf)) {
                $Requested = $saved
            }
        }
    }
    if (!$Requested) {
        $parent = Split-Path -Parent $Target
        if (Test-Path -LiteralPath (Join-Path $parent 'vodka-launcher.exe') -PathType Leaf) {
            $Requested = $parent
        }
    }
    if (!$Requested) {
        $default = Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json'
        if (Test-Path -LiteralPath $default -PathType Leaf) {
            $configured = (Read-VodkaConfig $default).paths.larpExe
            while ($configured) {
                $configured = Split-Path -Parent $configured
                if ($configured -and (Test-Path -LiteralPath (Join-Path $configured 'vodka-launcher.exe') -PathType Leaf)) {
                    $Requested = $configured
                    break
                }
            }
        }
    }
    if (!$Requested) { $Requested = Read-FolderPath 'Dossier VODKA contenant vodka.exe et vodka-launcher.exe' }
    $root = (Resolve-Path -LiteralPath $Requested).ProviderPath
    foreach ($exe in @('vodka.exe', 'vodka-launcher.exe')) {
        if (!(Test-Path -LiteralPath (Join-Path $root $exe) -PathType Leaf)) { throw "VODKA file missing in ${root}: $exe" }
    }
    $root
}

function Find-VodkaConfig($Reference) {
    $portable = Join-Path $Reference 'launcher-config.json'
    $legacy = 'F:\UserData\larp-launcher\launcher-config.json'
    $installed = Join-Path $env:APPDATA 'app.skuza.vodka\launcher-config.json'
    if ((Test-Path -LiteralPath $portable -PathType Leaf) -or
        (Test-Path -LiteralPath (Join-Path $Reference 'vodka-portable.txt') -PathType Leaf)) { return $portable }
    if (Test-Path -LiteralPath $legacy -PathType Leaf) { return $legacy }
    return $installed
}

function Get-CoopCore($Target, $Reference) {
    if (Test-Path -LiteralPath (Join-Path $Target 'payload') -PathType Container) {
        return Join-Path (Get-CoopPayload $Target $Reference) 'vodka-coop.exe'
    }
    return Join-Path $Target 'vodka-coop.exe'
}

function Set-CoopExternalMods($Preference, $Reference, $Enabled) {
    if (!$Enabled) {
        [IO.File]::Delete($Preference)
        return
    }
    $modsDir = Join-Path $Reference 'mods'
    if (!(Test-Path -LiteralPath $modsDir -PathType Container)) { throw "Mods folder not found: $modsDir" }
    Write-AtomicText $Preference $modsDir ([Text.UTF8Encoding]::new($false))
}

function Assert-VodkaGameClosed($Cores) {
    $game = Get-Process -Name 'vodka', 'vodka-coop' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path -in $Cores } | Select-Object -First 1
    if ($game) { throw 'Close the game before switching mode or removing co-op.' }
}

function Get-VodkaLauncher($Executable, $ConfigPath) {
    Get-Process -Name 'vodka-launcher' -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Path -and ($_.Path -eq $Executable -or (Find-VodkaConfig (Split-Path -Parent $_.Path)) -eq $ConfigPath)
        }
}

# VODKA's window starts with a run of the core (its NVIDIA check) under the installation lock, and refuses Play meanwhile
# without trying again. The antivirus scans a core it has never seen at its first start, which made that check long:
# have the scan happen here, before the window opens. --help changes nothing.
function Invoke-VodkaCoreOnce($Core) {
    try {
        $run = Start-Process -FilePath $Core -ArgumentList '--help' -WindowStyle Hidden -PassThru
        if (!$run.WaitForExit(60000)) { $run.Kill() }
    } catch { Write-Output "First run of the core skipped: $($_.Exception.Message)" }
}

function Close-VodkaLauncher($Executable, $ConfigPath) {
    foreach ($launcher in Get-VodkaLauncher $Executable $ConfigPath) {
        if (!$launcher.CloseMainWindow() -or !$launcher.WaitForExit(6000)) {
            throw 'Close the VODKA launcher, then click Play in TwinPort again.'
        }
    }
}

function Set-VodkaCore($ConfigPath, $Expected, $Core) {
    $bytes = [IO.File]::ReadAllBytes($ConfigPath)
    $skip = 0
    if ($bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191) { $skip = 3 }
    $encoding = [Text.UTF8Encoding]::new(($skip -ne 0), $true)
    $original = $encoding.GetString($bytes, $skip, $bytes.Length - $skip)
    if (($original | ConvertFrom-Json).paths.larpExe -ne $Expected) {
        throw 'The VODKA core changed meanwhile. Click Play in TwinPort again.'
    }
    # Replace the JSON value alone. Keep formatting, settings and unknown fields intact.
    $entries = [regex]::Matches($original, '"larpExe"\s*:\s*("(?:[^"\\]|\\.)*")')
    if ($entries.Count -ne 1) { throw 'Cannot find the core in the VODKA launcher settings.' }
    $value = $entries[0].Groups[1]
    $updated = $original.Substring(0, $value.Index) + (ConvertTo-Json -InputObject $Core -Compress) +
        $original.Substring($value.Index + $value.Length)
    if (($updated | ConvertFrom-Json).paths.larpExe -ne $Core) {
        throw 'The VODKA launcher settings do not allow a clean core switch.'
    }
    Write-AtomicText $ConfigPath $updated $encoding
}

function Write-AtomicText($Path, $Value, $Encoding) {
    $temporary = $Path + '.coop-' + [Guid]::NewGuid().ToString('N')
    try {
        [IO.File]::WriteAllText($temporary, $Value, $Encoding)
        if (Test-Path -LiteralPath $Path -PathType Leaf) {
            [IO.File]::Replace($temporary, $Path, [NullString]::Value)
        } else {
            [IO.File]::Move($temporary, $Path)
        }
    } finally {
        if (Test-Path -LiteralPath $temporary -PathType Leaf) { Remove-Item -LiteralPath $temporary }
    }
}

function Save-VodkaReference($Target, $Reference, $Game) {
    $local = Join-Path $Target $LocalSettings
    if (Test-Path -LiteralPath $local -PathType Leaf) {
        $current = Read-VodkaConfig $local
        if ($current.vodkaDir -eq $Reference -and $current.gameDir -eq $Game) { return }
    }
    @{ gameDir = $Game; vodkaDir = $Reference } | ConvertTo-Json | Set-Content -LiteralPath $local -Encoding UTF8
}

function Restore-VodkaSolo($Target, $Requested) {
    $reference = Find-VodkaReference $Target $Requested
    $config = Find-VodkaConfig $reference
    $solo = Join-Path $reference 'vodka.exe'
    Invoke-WithInstallLock $config {
        if (!(Test-Path -LiteralPath $config -PathType Leaf)) { return }
        $previous = (Read-VodkaConfig $config).paths.larpExe
        # Any co-op core of this package, whatever VODKA version it was selected for.
        if (!$previous -or [IO.Path]::GetFileName($previous) -ne 'vodka-coop.exe' -or
            !$previous.StartsWith($Target.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { return }
        Assert-VodkaGameClosed @($solo, $previous)
        Close-VodkaLauncher (Join-Path $reference 'vodka-launcher.exe') $config
        Assert-VodkaGameClosed @($solo, $previous)
        Set-VodkaCore $config $previous $solo
        Write-Output 'The VODKA launcher is back on its Solo core.'
    }
}
