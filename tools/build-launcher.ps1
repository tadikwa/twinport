# Build TwinPort.exe (Win32, static CRT, no dependency) into build\launcher.
# The build runs from a temporary drive letter so no path of this PC ends up in the binary.
param([string]$Drive = 'Y:')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
# In a Developer PowerShell the compiler is already set up: calling vcvars64 again fails there.
$setup = ''
if (!$env:VCINSTALLDIR) {
    $vcvars = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\*\BuildTools\VC\Auxiliary\Build\vcvars64.bat' |
        Select-Object -Last 1
    if (!$vcvars) { throw 'vcvars64.bat not found' }
    $setup = "call `"$($vcvars.FullName)`" >nul && "
}
if (Test-Path "$Drive\") { throw "$Drive is already in use" }
$out = Join-Path $repo 'build\launcher'
[void][IO.Directory]::CreateDirectory($out)
subst $Drive $repo
try {
    $cmd = $setup + "cd /d $Drive\launcher && " +
        "rc /nologo /fo $Drive\build\launcher\launcher.res launcher.rc && " +
        "cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE /GS /guard:cf main.cpp " +
        "/Fo$Drive\build\launcher\ /Fe$Drive\build\launcher\TwinPort.exe " +
        "$Drive\build\launcher\launcher.res /link /SUBSYSTEM:WINDOWS /DEBUG:NONE /GUARD:CF /DYNAMICBASE /NXCOMPAT " +
        "user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib dwmapi.lib iphlpapi.lib hid.lib"
    cmd /c $cmd
    if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
} finally { subst $Drive /D }
$exe = Join-Path $out 'TwinPort.exe'
Write-Output "$exe  $((Get-Item $exe).Length) bytes  SHA-256 $((Get-FileHash $exe).Hash)"
