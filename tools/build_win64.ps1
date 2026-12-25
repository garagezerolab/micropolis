$ErrorActionPreference = "Stop"
$root = "C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360"
$build = "$root\build_win64"
$outExe = "$root\dist\Micropolis360_Portable.exe"
$vcvars = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"

if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found at $vcvars"
}

New-Item -ItemType Directory -Force -Path $build | Out-Null
New-Item -ItemType Directory -Force -Path "$root\dist" | Out-Null

$engineFiles = Get-ChildItem "$root\engine\*.cpp" | ForEach-Object { "`"$($_.FullName)`"" }
$srcFiles = @(
    "$root\src\platform_win32.cpp",
    "$root\src\app.cpp",
    "$root\src\mesh_builder.cpp",
    "$root\src\textures.cpp",
    "$root\src\ui.cpp",
    "$root\src\localization.cpp",
    "$root\src\audio.cpp"
) | ForEach-Object { "`"$_`"" }

$engineCpp = $engineFiles -join " "
$srcCpp = $srcFiles -join " "
$cmd = @"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b 1
cd /d "$build"
echo [1/3] Compiling embedded Win32 RCDATA resources...
rc /nologo /fo "$build\win32_assets.res" "$root\src\win32_assets.rc"
if errorlevel 1 exit /b 1
echo [2/3] Compiling engine + Windows D3D11 host (/O2 /MT /std:c++17)...
cl /nologo /O2 /MT /std:c++17 /EHsc /MP /D_CRT_SECURE_NO_WARNINGS /DWINVER=0x0601 /D_WIN32_WINNT=0x0601 /I"$root\engine" /Fo"$build\\" /c $engineCpp
if errorlevel 1 exit /b 1
cl /nologo /O2 /MT /std:c++17 /EHsc /MP /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DWINVER=0x0601 /D_WIN32_WINNT=0x0601 /I"$root\src" /I"$root\engine" /Fo"$build\\" /c $srcCpp
if errorlevel 1 exit /b 1
echo [3/3] Linking single-file portable executable...
link /nologo /OUT:"$outExe" /SUBSYSTEM:WINDOWS "$build\*.obj" "$build\win32_assets.res" d3d11.lib dxgi.lib d3dcompiler.lib xinput9_1_0.lib winmm.lib user32.lib gdi32.lib ws2_32.lib
if errorlevel 1 exit /b 1
echo === DEPENDENTS ===
dumpbin /nologo /dependents "$outExe"
"@

$bat = "$build\do_build.bat"
Set-Content -Path $bat -Value $cmd -Encoding ASCII
& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) {
    throw "Windows x64 build failed with exit code $LASTEXITCODE"
}
Get-Item $outExe | Select-Object Name, Length, LastWriteTime
