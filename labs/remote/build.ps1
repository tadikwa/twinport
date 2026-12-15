param([string]$Destination)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$isolatedPackages = [IO.Path]::GetFullPath((Join-Path $root '../browser/.venv/Lib/site-packages'))
$build = Join-Path $root '.bundle'
$out = if ($Destination) { [IO.Path]::GetFullPath($Destination) } else { Join-Path $root 'out' }
New-Item -ItemType Directory -Force -Path $build, $out | Out-Null
$env:PYINSTALLER_CONFIG_DIR = Join-Path $build 'cache'
$env:PYTHONPATH = $isolatedPackages
$python = (Get-Command python).Source
$arguments = @('-B', '-m', 'PyInstaller', '--noconfirm',
    '--workpath', ('"' + (Join-Path $build 'work') + '"'), '--distpath', ('"' + $out + '"'),
    ('"' + (Join-Path $root 'TwinPortClient.spec') + '"'))
$p = Start-Process -FilePath $python -ArgumentList $arguments -WorkingDirectory $root -WindowStyle Hidden -RedirectStandardOutput (Join-Path $build 'pack-out.log') -RedirectStandardError (Join-Path $build 'pack.log') -PassThru
try { $p.PriorityClass = 'BelowNormal' } catch { }
$p.WaitForExit()
if ($p.ExitCode -ne 0) {
    Get-Content -LiteralPath (Join-Path $build 'pack.log') -Tail 30
    exit $p.ExitCode
}
Get-Item -LiteralPath (Join-Path $out 'TwinPortClient.exe') | Select-Object Name, Length
