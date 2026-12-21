# Read-only state for the launcher, as key=value lines. Never prompts and never writes.
param([string]$Vodka)
. "$PSScriptRoot\common.ps1"
. "$PSScriptRoot\launcher.ps1"

function Out-Key($Key, $Value) { Write-Output "$Key=$Value" }

$target = (Resolve-Path -LiteralPath "$PSScriptRoot\..").ProviderPath
$versions = Join-Path $target 'versions.json'
if (Test-Path -LiteralPath $versions -PathType Leaf) {
    $known = Get-Content -Raw -LiteralPath $versions | ConvertFrom-Json
    Out-Key supported ((@($known.PSObject.Properties.Value) | Sort-Object -Unique) -join ',')
}
function Read-FolderPath { throw 'VODKA not found: choose its folder with Setup.' }
try { $reference = Find-VodkaReference $target $Vodka } catch { Write-Output "ERROR: $($_.Exception.Message)"; return }
Out-Key vodkaDir $reference
$version = if ($known) { Get-VodkaVersion $target $reference }
Out-Key version $(if ($version) { $version } else { 'unknown' })

$coop = $null
try { $coop = Get-CoopCore $target $reference } catch { }
Out-Key coopReady $(if ($coop -and (Test-Path -LiteralPath $coop -PathType Leaf)) { 'yes' } else { 'no' })

$mods = Join-Path $reference 'mods'
if (Test-Path -LiteralPath $mods -PathType Container) {
    Out-Key modsDir $mods
    Out-Key kerosene $(if (Get-ChildItem -LiteralPath $mods -Filter 'Kerosene*.asi' -File) { 'yes' } else { 'no' })
}

$config = Find-VodkaConfig $reference
$portable = $config -eq (Join-Path $reference 'launcher-config.json')
Out-Key config $(if ($portable) { 'portable' } else { 'installed' })
$logs = Join-Path (Split-Path -Parent $config) 'logs'
if (Test-Path -LiteralPath $logs -PathType Container) { Out-Key logsDir $logs }
if (Test-Path -LiteralPath $config -PathType Leaf) {
    $settings = Read-VodkaConfig $config
    $core = $settings.paths.larpExe
    Out-Key mode $(if ([IO.Path]::GetFileName($core) -eq 'vodka-coop.exe') { 'Coop' }
                   elseif ($core -eq (Join-Path $reference 'vodka.exe')) { 'Solo' } else { 'Other' })
    if ($settings.launch.disableNativeMods) { Out-Key nativeModsDisabled yes }
    # PlayStation pads: auto/native = the runner's HID reader, sdl = SDL (TwinPort's launcher counts them the same way).
    if ($settings.launch.dsInput) { Out-Key dsInput $settings.launch.dsInput }
} else {
    Write-Output 'ERROR: open the VODKA launcher once and choose your game folder.'
}
if ($coop) {
    $preference = Join-Path (Split-Path -Parent $coop) 'coop-external-mods.txt'
    Out-Key externalMods $(if (Test-Path -LiteralPath $preference -PathType Leaf) { 'On' } else { 'Off' })
}
