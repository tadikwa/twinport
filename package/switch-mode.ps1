param(
    [ValidateSet('Solo', 'Coop')][string]$Mode,
    [ValidateSet('On', 'Off')][string]$ExternalMods,
    [string]$Vodka,
    # Direct Play: vodka-launcher.exe --play starts the game with the saved settings, without its window
    # (VODKA 0.9.0 and later; an open launcher of the same installation receives the request).
    [switch]$Direct
)
. "$PSScriptRoot\common.ps1"
. "$PSScriptRoot\launcher.ps1"

$target = (Resolve-Path -LiteralPath "$PSScriptRoot\..").ProviderPath
$reference = Find-VodkaReference $target $Vodka
$config = Find-VodkaConfig $reference
$launcher = Join-Path $reference 'vodka-launcher.exe'
$solo = Join-Path $reference 'vodka.exe'
$coop = Get-CoopCore $target $reference
$preference = Join-Path (Split-Path -Parent $coop) 'coop-external-mods.txt'
Assert-NormalDirectory $target
if (!(Test-Path -LiteralPath $config -PathType Leaf)) {
    throw 'Open the VODKA launcher once and choose your game folder.'
}

Invoke-WithInstallLock $target {
    Invoke-WithInstallLock $config {
        $settings = Read-VodkaConfig $config
        $previous = $settings.paths.larpExe
        $modsEnabled = Test-Path -LiteralPath $preference -PathType Leaf
        if (!$Mode) {
            $remembered = if ([IO.Path]::GetFileName($previous) -eq 'vodka-coop.exe') { 'Coop' } else { 'Solo' }
            $modsStatus = if ($modsEnabled) { 'actives' } else { 'desactives' }
            Write-Output '1. Solo   Original VODKA core and your usual mods'
            Write-Output '2. Coop   Local co-op'
            Write-Output "3. Coop   Toggle external mods (now $modsStatus)"
            $Mode = switch ((Read-Host "Mode [$remembered], or Q to quit").Trim()) {
                '' { $remembered }
                '1' { 'Solo' }
                '2' { 'Coop' }
                '3' {
                    $ExternalMods = if ($modsEnabled) { 'Off' } else { 'On' }
                    'Coop'
                }
                'Q' { 'Quit' }
                default { throw 'Type 1 for Solo, 2 for Coop, 3 for mods or Q to quit.' }
            }
            if ($Mode -eq 'Quit') { return }
        }
        $core = if ($Mode -eq 'Solo') { $solo } else { $coop }
        $cores = @($previous, $solo, $coop)
        Assert-VodkaGameClosed $cores
        if ($Mode -eq 'Coop') {
            & "$PSScriptRoot\play.ps1" -Mode Check -GameDir $settings.paths.gameDir -Vodka $reference
            if ($ExternalMods) {
                Set-CoopExternalMods $preference $reference ($ExternalMods -eq 'On')
                Write-Output "External mods in co-op: $ExternalMods."
            }
            if ($settings.launch.disableNativeMods -and (Test-Path -LiteralPath $preference -PathType Leaf)) {
                Write-Output 'Mods are disabled in the VODKA launcher. That setting wins.'
            }
        } elseif ($ExternalMods) {
            throw 'Use -Mode Coop to choose external mods.'
        }
        Save-VodkaReference $target $reference $settings.paths.gameDir
        # The co-op runner sits in TwinPort\payload, away from VODKA's SDL3.dll: without it the runner
        # reads XInput pads only (no Switch Pro, no 8BitDo outside X-input mode). It reads LARP_SDL_PATH
        # (and finds VODKA's fsr and xess folders from it), which only a VODKA launcher started from here passes on.
        $sdl = $Mode -eq 'Coop' -and (Test-Path -LiteralPath (Join-Path $reference 'SDL3.dll') -PathType Leaf)
        if ($previous -ne $core) {
            Close-VodkaLauncher $launcher $config
            Assert-VodkaGameClosed $cores
            Set-VodkaCore $config $previous $core
        } elseif (Get-VodkaLauncher $launcher $config) {
            if (!$sdl -and !$Direct) {
                Write-Output "$Mode mode already selected in the open VODKA launcher."
                return
            }
            if ($sdl) {
                # Opened earlier, it may lack LARP_SDL_PATH: restart it (or ask for it, when it does not close).
                Write-Output 'Restarting the VODKA launcher so the co-op game reads every controller.'
                Close-VodkaLauncher $launcher $config
                Assert-VodkaGameClosed $cores
            }
        }
        if ($sdl -and !$env:LARP_SDL_PATH) { $env:LARP_SDL_PATH = $reference }
        # Controller mappings shipped with TwinPort (SDL_GameControllerDB): SDL reads them at its start. A file set by the player wins.
        $mappings = Join-Path (Split-Path -Parent $core) 'gamecontrollerdb.txt'
        if ($sdl -and !$env:SDL_GAMECONTROLLERCONFIG_FILE -and (Test-Path -LiteralPath $mappings -PathType Leaf)) { $env:SDL_GAMECONTROLLERCONFIG_FILE = $mappings }
        $start = @{ FilePath = $launcher; WorkingDirectory = [WildcardPattern]::Escape($reference) }
        if ($Direct) { $start.ArgumentList = '--play' }
        Invoke-VodkaCoreOnce $core
        try {
            Start-Process @start
        } catch {
            if ($previous -ne $core) { Set-VodkaCore $config $core $previous }
            throw
        }
        if ($Direct) { Write-Output "$Mode mode selected. The game is starting." }
        else { Write-Output "$Mode mode selected. Click Play in VODKA." }
    }
}
