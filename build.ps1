param([switch]$Package, [switch]$Test, [switch]$Dev)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
$version = '1.3.2'
# 调试产物与正式版分目录生成，禁止打包调试版本。
if ($Dev -and $Package) { throw 'Development builds cannot be packaged.' }
if (!$Dev) { throw 'Use -Dev on feat/random-event. Build releases from main.' }
$dest = Join-Path $repo $(if ($Dev) { 'build/dev' } else { 'build' })
# 只启用随机事件，保留其他模块的正式版日志级别。
$defines = '/DLVT_RANDOM_EVENT=1'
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
    & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /O2 /MT /EHsc /DNOMINMAX $defines /LD "/I$repo/src" "$repo/src/main.cpp" "$repo/src/menu-window.cpp" vicehook.lib user32.lib comctl32.lib psapi.lib /link /out:LittleViceTweaks.asi
    if ($LASTEXITCODE) { throw 'Plugin build failed' }
    & dumpbin.exe /imports LittleViceTweaks.asi | Select-String 'ViceHook|nativeWatch|keyboardHandler|nativeCall|getPad|drawLine|drawPoly'
    if ($LASTEXITCODE) { throw 'Import check failed' }
    if ($Test) {
        & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /O2 /MT /EHsc /DNOMINMAX "/I$repo/src" "$repo/tests/menu-window-test.cpp" menu-window.obj user32.lib comctl32.lib psapi.lib /link /out:menu-window-test.exe
        if ($LASTEXITCODE) { throw 'Menu window test build failed' }
        & ./menu-window-test.exe
        if ($LASTEXITCODE) { throw 'Menu window test failed' }
        foreach ($testName in 'settings-test','runtime-test','case-link-test','loot-probe-test') {
            & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /O2 /MT /EHsc /DNOMINMAX $defines "/I$repo/src" "$repo/tests/$testName.cpp" /link "/out:$testName.exe"
            if ($LASTEXITCODE) { throw "$testName build failed" }
            & "./$testName.exe"
            if ($LASTEXITCODE) { throw "$testName failed" }
        }
        # 两种模拟宿主分别运行，测试 DLL 只放在隔离目录，绝不进入发布包。
        $mockDir = Join-Path $dest 'loader-test'
        New-Item -ItemType Directory -Force -Path $mockDir | Out-Null
        $stubDef = Join-Path $mockDir 'mock.def'
        Get-Content "$repo/src/vicehook.def" | ForEach-Object {
            if ($_ -match '^\s+\w+$' -and $_ -notmatch '(script|keyboardHandler)(Unregister|Register)$') {
                "$_=unusedApi"
            } else { $_ }
        } | Set-Content $stubDef -Encoding ascii
        & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /MT /EHsc "/I$repo/src" "$repo/tests/loader-test.cpp" /link "/out:$mockDir/loader-test.exe"
        if ($LASTEXITCODE) { throw 'Loader test build failed' }
        foreach ($mode in 'vicehook','vise') {
            $define = if ($mode -eq 'vise') { '/DTEST_VISE' } else { '/DTEST_ORIGINAL' }
            & cl.exe /nologo /std:c++20 /utf-8 /W4 /WX /MT /EHsc /LD $define "$repo/tests/loader-stub.cpp" /link "/def:$stubDef" "/out:$mockDir/ViceHook.dll"
            if ($LASTEXITCODE) { throw "Mock build failed for $mode" }
            & "$mockDir/loader-test.exe" $mode './LittleViceTweaks.asi'
            if ($LASTEXITCODE) { throw "Loader test failed for $mode" }
        }
    }
    if ($Package) {
        New-Item -ItemType Directory -Force -Path "$repo/dist" | Out-Null
        Compress-Archive -LiteralPath LittleViceTweaks.asi,"$repo/licenses" -DestinationPath "$repo/dist/LittleViceTweaks-v$version.zip" -Force
    }
} finally { Pop-Location }
