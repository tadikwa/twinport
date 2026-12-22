# Off-game check of the TV screen: builds tools/tv-snapshot.cpp (it includes launcher/main.cpp), checks the
# controller logic and draws the screen into BMP files, in a temporary package folder. Opens no window.
param([string]$Language = 'en', [string]$Out = (Join-Path $env:TEMP 'twinport-tv-snapshot'))
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$vcvars = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\*\BuildTools\VC\Auxiliary\Build\vcvars64.bat' | Select-Object -Last 1
if (!$vcvars) { throw 'vcvars64.bat not found' }
$pkg = Join-Path $Out 'pkg'
Remove-Item -Recurse -Force $Out -ErrorAction SilentlyContinue
[void][IO.Directory]::CreateDirectory($pkg)
Copy-Item -Recurse (Join-Path $repo 'lang') $pkg
Set-Content (Join-Path $pkg 'language.txt') $Language -NoNewline
cmd /c "call `"$($vcvars.FullName)`" >nul && cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE `"$repo\tools\tv-snapshot.cpp`" /Fo`"$Out\\`" /Fe`"$Out\tv-snapshot.exe`" /link /SUBSYSTEM:CONSOLE user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib dwmapi.lib iphlpapi.lib hid.lib"
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
& "$Out\tv-snapshot.exe" $pkg $Out
if ($LASTEXITCODE) { throw "TV checks failed ($LASTEXITCODE)" }
Get-ChildItem $Out -Filter *.bmp | ForEach-Object FullName
