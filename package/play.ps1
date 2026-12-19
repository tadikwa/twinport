param(
    [string]$GameDir,
    [ValidateSet('Play', 'Solo', 'Check', 'Map', 'PrepareLauncher')][string]$Mode = 'Play',
    [ValidateSet('3840x2160', '2560x1440', '1920x1080')][string]$Resolution = '3840x2160',
    [switch]$FullPipelines,
    [string]$Vodka
)
. "$PSScriptRoot\common.ps1"

$target = (Resolve-Path -LiteralPath "$PSScriptRoot\..").ProviderPath.TrimEnd('\')
$payload = Join-Path $target 'payload'
$portable = Test-Path -LiteralPath $payload -PathType Container
$runner = if ($portable) { $payload } else { $target }
$config = Join-Path $target $LocalSettings
if ($portable -and (Test-Path -LiteralPath "$target\versions.json" -PathType Leaf)) {
    $reference = $Vodka
    if (!$reference -and (Test-Path -LiteralPath $config -PathType Leaf)) {
        $reference = (Get-Content -Raw -LiteralPath $config | ConvertFrom-Json).vodkaDir
    }
    if (!$reference) { $reference = Split-Path -Parent $target }
    $runner = Get-CoopPayload $target $reference
}
if (!$GameDir) {
    if (Test-Path -LiteralPath $config -PathType Leaf) {
        $GameDir = (Get-Content -Raw -LiteralPath $config | ConvertFrom-Json).gameDir
    }
    if (!$GameDir) { $GameDir = Find-ConfiguredGame }
    if (!$GameDir) { $GameDir = Read-FolderPath 'Dossier GTA VI contenant game_scarlett_master.exe' }
}
$game = (Resolve-Path -LiteralPath $GameDir).ProviderPath
Assert-NormalDirectory $runner
$profile = $target + '-profile'
Assert-SeparateGameFolder $target $game

Invoke-WithInstallLock $target {
    $build = Get-Content -Raw -LiteralPath "$runner\game-build.json" | ConvertFrom-Json
    foreach ($file in $build.PSObject.Properties) {
        Assert-Digest (Join-Path $game $file.Name) $file.Value
    }
    $extra = @(Get-ChildItem -LiteralPath $game -Filter '*.dll' -File | Where-Object Name -NotIn $build.PSObject.Properties.Name)
    if ($extra) {
        throw "Unexpected game directory DLL: $($extra.Name -join ', '). " +
            "Co-op starts only with the original DLL files in the game folder: $game. " +
            "These files come from something else (ReShade, a mod loader, an emulator or VODKA extracted there). " +
            "Move them out of that folder, then click Play again."
    }
    $hashes = Get-Content -Raw -LiteralPath "$runner\hashes.json" | ConvertFrom-Json
    if ($portable) { Complete-CoopPayload $runner $reference $hashes }
    foreach ($file in $hashes.PSObject.Properties) {
        Assert-Digest (Join-Path $runner $file.Name) $file.Value
    }
    $runtime = Get-Content -Raw -LiteralPath "$target\payload\runtimes.json" | ConvertFrom-Json
    $missing = $portable -and ($runtime.PSObject.Properties | Where-Object {
        !(Test-Path -LiteralPath (Join-Path $runner $_.Name) -PathType Leaf)
    } | Select-Object -First 1)
    if ($missing -and !$Vodka) {
        $parent = Split-Path -Parent $target
        $Vodka = if (Test-Path -LiteralPath (Join-Path $parent 'vodka.exe') -PathType Leaf) {
            $parent
        } else {
            Read-FolderPath 'Dossier VODKA contenant vodka.exe'
        }
    }
    if ($missing) {
        $reference = (Resolve-Path -LiteralPath $Vodka).ProviderPath
        Copy-GraphicsRuntime $reference $runner $runtime
    }
    foreach ($file in $runtime.PSObject.Properties) {
        Assert-Digest (Join-Path $runner $file.Name) $file.Value
    }
    if ($portable -and !(Test-Path -LiteralPath $config)) {
        @{ gameDir = $game } | ConvertTo-Json | Set-Content -LiteralPath $config -Encoding UTF8
    }
    if ($Mode -in @('Check', 'PrepareLauncher')) {
        Write-Output 'Runtime and game build fingerprints match.'
        if ($Mode -eq 'PrepareLauncher') {
            Write-Output 'In the VODKA launcher, open Settings > Game and folders.'
            Write-Output 'As the VODKA core (vodka.exe), select the file below. Keep your data and cache folders, then click Play.'
            Write-Output (Join-Path $runner 'vodka-coop.exe')
        }
        return
    }

    if (!(Test-Path -LiteralPath $profile)) {
        [void][IO.Directory]::CreateDirectory($profile)
        Set-Content -LiteralPath (Join-Path $profile $Marker) -Value $ProfileVersion -Encoding ASCII
    }
    Assert-NormalDirectory $profile
    if ((Get-Content -LiteralPath (Join-Path $profile $Marker) -Raw).Trim() -ne $ProfileVersion) {
        throw 'The profile folder is not owned by this version of VODKA Local Co-op.'
    }
    foreach ($name in @('data', 'cache', 'logs')) {
        $directory = Join-Path $profile $name
        [void][IO.Directory]::CreateDirectory($directory)
        Assert-NormalDirectory $directory
    }

    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = Join-Path $runner 'vodka-coop.exe'
    $info.WorkingDirectory = $runner
    $title = Join-Path $game 'game_scarlett_master.exe'
    $info.Arguments = 'run "' + $title + '" --console series-x'
    if ($Mode -ne 'Map') { $info.Arguments += ' --execute' }
    $info.UseShellExecute = $false
    foreach ($name in @($info.EnvironmentVariables.Keys)) {
        if ($name -match '^(LARP_|VICTORY_|SHVI_)') { $info.EnvironmentVariables.Remove($name) }
    }
    $externalMods = $Mode -eq 'Play' -and (Test-Path -LiteralPath "$runner\coop-external-mods.txt" -PathType Leaf)
    $settings = @{
        LARP_GAME_DIR = $game
        LARP_DATA_DIR = "$profile\data"
        LARP_CACHE_DIR = "$profile\cache"
        LARP_SHADER_REPLACE = "$runner\shader-replace"
        LARP_DLSS_PATH = "$runner\dlss"
        LARP_RESOLUTION = $Resolution
        LARP_UPSCALER = 'dlss'
        LARP_UPSCALER_SCALE = '0.666667'
        LARP_FRAME_GENERATION = 'off'
        LARP_NV_PROFILE = '0'
        LARP_LAZY_PIPELINES = $(if ($FullPipelines) { '0' } else { '1' })
        LARP_NO_MODS = $(if ($externalMods) { '0' } else { '1' })
        LARP_LOG = 'info'
        VICTORY_SCRIPTHOOK_DIR = $runner
        VICTORY_SCRIPTHOOK = $(if ($Mode -eq 'Play') { '1' } else { '0' })
    }
    foreach ($item in $settings.GetEnumerator()) { $info.EnvironmentVariables[$item.Key] = $item.Value }
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($info)
    try {
        Write-Output "VODKA process: $($process.Id). Logs: $profile\logs"
        $stdout = [IO.File]::Open("$profile\logs\$Mode.out.log", 'Create', 'Write', 'Read')
        try {
            $stderr = [IO.File]::Open("$profile\logs\$Mode.err.log", 'Create', 'Write', 'Read')
            try {
                $outTask = $process.StandardOutput.BaseStream.CopyToAsync($stdout)
                $errTask = $process.StandardError.BaseStream.CopyToAsync($stderr)
                $process.WaitForExit()
                [Threading.Tasks.Task]::WaitAll(@($outTask, $errTask))
            } finally { $stderr.Dispose() }
        } finally { $stdout.Dispose() }
        if ($process.ExitCode) { throw "VODKA returned $($process.ExitCode). See the isolated logs." }
    } finally { $process.Dispose() }
}
