param([switch]$Package, [switch]$Test)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
$version = '1.0.0'
$dest = Join-Path $repo 'build'
New-Item -ItemType Directory -Force -Path $dest | Out-Null
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC x64 not found' }
$envLines = & "$env:SystemRoot/System32/cmd.exe" /d /c ('call "{0}\VC\Auxiliary\Build\vcvars64.bat" >nul && set' -f $vs)
if ($LASTEXITCODE) { throw 'MSVC environment failed' }
foreach ($line in $envLines) {
    if ($line -match '^(Path|INCLUDE|LIB|LIBPATH)=(.*)$') {
        [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process')
    }
}
Push-Location $dest
try {
    & lib.exe /nologo /machine:x64 "/def:$repo/src/vicehook.def" /out:vicehook.lib
    if ($LASTEXITCODE) { throw 'Import library failed' }
    & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /O2 /MT /EHsc /DNOMINMAX /LD "/I$repo/src" "$repo/src/main.cpp" vicehook.lib user32.lib /link /out:LittleViceTweaks.asi
    if ($LASTEXITCODE) { throw 'Plugin build failed' }
    & dumpbin.exe /imports LittleViceTweaks.asi | Select-String 'ViceHook|nativeWatch|keyboardHandler|nativeCall|getPad|drawLine|drawPoly'
    if ($LASTEXITCODE) { throw 'Import check failed' }
    if ($Test) {
        & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /O2 /MT /EHsc /DNOMINMAX "/I$repo/src" "$repo/tests/settings-test.cpp" /link /out:settings-test.exe
        if ($LASTEXITCODE) { throw 'Test build failed' }
        & ./settings-test.exe
        if ($LASTEXITCODE) { throw 'Tests failed' }
    }
    if ($Package) {
        New-Item -ItemType Directory -Force -Path "$repo/dist" | Out-Null
        Compress-Archive -LiteralPath LittleViceTweaks.asi -DestinationPath "$repo/dist/LittleViceTweaks-v$version.zip" -Force
    }
} finally { Pop-Location }
