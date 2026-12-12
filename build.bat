@echo off
rem Builds HeavyWeight.asi (a Kerosene addon) with MSVC. Needs Visual Studio 2022 with "Desktop development with C++".
setlocal
cd /d "%~dp0"
if not defined KSRC set "KSRC=%~dp0..\Kerosene"
if not exist "%KSRC%\include\kerosene_addon.h" (echo Get Kerosene 0.10.0 or newer beside this folder: git clone https://github.com/ACDevkit/Kerosene ..\Kerosene & exit /b 1)
set "VHSDK=%KSRC%\sdk\vicehook"
where cl >nul 2>&1 && goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (echo Visual Studio's C++ compiler was not found. & exit /b 1)
call "%VCVARS%" >nul
:have_cl
if not exist build mkdir build
lib /nologo /def:"%VHSDK%\ViceHook.def" /machine:x64 /out:build\ViceHook.lib >nul || exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /I"%KSRC%\include" /I"%VHSDK%\inc" heavy_weight.cpp /Fo:build\ /Fe:build\HeavyWeight.asi /link /NOLOGO /MAP:build\HeavyWeight.map /LIBPATH:build ViceHook.lib user32.lib || exit /b 1
echo Built build\HeavyWeight.asi
