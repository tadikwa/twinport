# Restores the Solo core in the VODKA launcher. The TwinPort folder can then be deleted.
param(
    [switch]$Portable,
    [string]$Vodka
)
. "$PSScriptRoot\common.ps1"
. "$PSScriptRoot\launcher.ps1"

$target = (Resolve-Path -LiteralPath "$PSScriptRoot\..").ProviderPath
Assert-NormalDirectory $target
if (!(Test-Path -LiteralPath "$target\payload" -PathType Container)) {
    throw 'TwinPort folder not found.'
}
Invoke-WithInstallLock $target { Restore-VodkaSolo $target $Vodka }
Write-Output "You can now delete this folder: $target"
