# Build TwinPort.exe, minimal-game.exe and the header tests into build/, then run the tests.
# Needs Visual Studio Build Tools (C++). Run from any folder: powershell -File tools\build.ps1
# The build runs from a temporary drive letter so no path of your PC ends up in the binaries.
param([string]$Drive = 'Y:')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$vcvars = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat' -ErrorAction SilentlyContinue |
    Select-Object -Last 1
if (!$vcvars) { throw 'vcvars64.bat not found: install Visual Studio Build Tools with the C++ workload' }
if (Test-Path "$Drive\") { throw "$Drive is already in use: pass -Drive with a free letter" }
[void][IO.Directory]::CreateDirectory((Join-Path $repo 'build'))
subst $Drive $repo
try {
    $flags = '/nologo /O2 /MT /W4 /GS /guard:cf /DUNICODE /D_UNICODE'
    $link = '/link /DEBUG:NONE /GUARD:CF /DYNAMICBASE /NXCOMPAT'
    $cmd = "call `"$($vcvars.FullName)`" >nul && cd /d $Drive\build && " +
        "rc /nologo /fo app.res ..\src\app.rc && " +
        "cl $flags /std:c++17 /EHsc ..\src\main.cpp app.res /FeTwinPort.exe $link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib dwmapi.lib && " +
        "cl $flags /std:c11 ..\examples\minimal_game.c /Feminimal-game.exe $link /SUBSYSTEM:CONSOLE xinput.lib && " +
        "cl $flags /std:c11 ..\tests\test_twinport.c /Fetest_twinport.exe $link /SUBSYSTEM:CONSOLE && " +
        "cl $flags /std:c++17 /EHsc /Tp..\tests\test_twinport.c /Fetest_twinport_cpp.exe $link /SUBSYSTEM:CONSOLE && " +
        "if not exist test-scratch mkdir test-scratch && " +
        ".\test_twinport.exe test-scratch && .\test_twinport_cpp.exe test-scratch"
    cmd /c $cmd
    if ($LASTEXITCODE) { throw "build or tests failed ($LASTEXITCODE)" }
} finally { subst $Drive /D }
Get-ChildItem (Join-Path $repo 'build\*.exe') | ForEach-Object {
    "{0,-24} {1,8} bytes  SHA-256 {2}" -f $_.Name, $_.Length, (Get-FileHash $_.FullName).Hash
}
