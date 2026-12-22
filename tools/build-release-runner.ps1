# Build a delivery runner (vodka.exe) from a patched VODKA checkout in _work.
# The build runs from a temporary drive letter so the user's work path is never embedded,
# and Rust diagnostics paths are remapped to /build/vodka-coop (see docs/BUILD.md).
param(
    [Parameter(Mandatory = $true)][string]$Checkout,   # folder name under _work, e.g. vodka-090
    [Parameter(Mandatory = $true)][string]$BuildId,    # e.g. 0.3.1-twinport+vodka.0.7.2
    [Parameter(Mandatory = $true)][string]$TargetName, # folder name under _work, e.g. rust-release-090
    [string]$Drive = 'Z:'
)
$ErrorActionPreference = 'Stop'
$work = Join-Path (Split-Path $PSScriptRoot -Parent) '_work'
if (-not (Test-Path (Join-Path $work "$Checkout\Cargo.toml"))) { throw "Checkout introuvable : $Checkout" }
if (Test-Path "$Drive\") { throw "$Drive est deja utilise : choisir une autre lettre avec -Drive" }

$vcvars = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\*\BuildTools\VC\Auxiliary\Build\vcvars64.bat' |
    Sort-Object FullName -Descending | Select-Object -First 1
subst $Drive $work
try {
    $env:CARGO_HOME = "$Drive\cargo-home"
    $env:CARGO_TARGET_DIR = "$Drive\$TargetName"
    $env:DXC = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe'
    $env:VODKA_BUILD_ID = $BuildId
    $env:CARGO_PROFILE_RELEASE_DEBUG = '0'
    $env:CARGO_ENCODED_RUSTFLAGS = @(
        # Same CPU baseline as the official build (its build-release.ps1); VODKA already requires AVX2.
        '-C', 'target-cpu=x86-64-v3',
        "--remap-path-prefix=$Drive\=/build/vodka-coop/",
        "--remap-path-prefix=$Drive/=/build/vodka-coop/",
        '-C', 'link-arg=/PDBALTPATH:vodka-coop.pdb'
    ) -join [char]31
    $cmd = "call `"$($vcvars.FullName)`" >nul && cd /d $Drive\$Checkout && " +
        'cargo build --locked --offline --release -p larp --target x86_64-pc-windows-msvc && ' +
        'cargo test --locked --offline --release -p larp-hle --lib modules::gameinput --target x86_64-pc-windows-msvc'
    cmd /c $cmd
    if ($LASTEXITCODE -ne 0) { throw "Echec de la compilation ou des tests ($LASTEXITCODE)" }
} finally {
    subst $Drive /D
}
$exe = Join-Path $work "$TargetName\x86_64-pc-windows-msvc\release\vodka.exe"
Get-FileHash $exe -Algorithm SHA256 | Format-List Path, Hash
