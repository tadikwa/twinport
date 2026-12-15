# -SitePackages: a venv's Lib\site-packages with aiortc, av, aiohttp, zeroconf, cryptography, spake2.
param([string]$Destination, [string]$SitePackages)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$isolatedPackages = if ($SitePackages) { [IO.Path]::GetFullPath($SitePackages) } else { [IO.Path]::GetFullPath((Join-Path $root '../browser/.venv/Lib/site-packages')) }
$build = Join-Path $root '.bundle'
$out = if ($Destination) { [IO.Path]::GetFullPath($Destination) } else { Join-Path $root 'out' }
New-Item -ItemType Directory -Force -Path $build, $out | Out-Null
$env:PYINSTALLER_CONFIG_DIR = Join-Path $build 'cache'
$env:PYTHONPATH = $isolatedPackages
$python = (Get-Command python).Source
$arguments = @('-B', '-m', 'PyInstaller', '--noconfirm',
    '--workpath', ('"' + (Join-Path $build 'work') + '"'), '--distpath', ('"' + $out + '"'),
    ('"' + (Join-Path $root 'TwinPortClient.spec') + '"'))
# One string: an argument array loses the quotes around paths with spaces (the exe landed in E:\05).
$p = Start-Process -FilePath $python -ArgumentList ($arguments -join ' ') -WorkingDirectory $root -WindowStyle Hidden -RedirectStandardOutput (Join-Path $build 'pack-out.log') -RedirectStandardError (Join-Path $build 'pack.log') -PassThru
try { $p.PriorityClass = 'BelowNormal' } catch { }
$p.WaitForExit()
if ($p.ExitCode -ne 0) {
    Get-Content -LiteralPath (Join-Path $build 'pack.log') -Tail 30
    exit $p.ExitCode
}
Get-Item -LiteralPath (Join-Path $out 'TwinPortClient.exe') | Select-Object Name, Length
