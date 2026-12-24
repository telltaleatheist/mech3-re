@echo off
rem Builds the 32-bit Indeo helper mw3indeo.exe (docs/fmv.md, The Indeo
rem helper) into build-win\, beside mw3.exe: clang-cl -m32 against Visual
rem Studio's x86 libraries and the Windows SDK's (the default C++ workload
rem has both). One file, Windows' own libraries only, the CRT linked in; a
rem GUI program, so no console opens when mw3 starts it. /Brepro and no path
rem in it: the same code and tools give the same file, in any folder.
rem Usage: tools\windows\build_indeo.cmd [output folder, default build-win] [check]
rem   check   mw3indeo_check.exe instead, the development check (docs/windows.md)
setlocal
cd /d "%~dp0\..\.."
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS (echo No Visual Studio with the C++ tools found. & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
set OUT=%~1
if "%OUT%"=="" set OUT=build-win
if not exist "%OUT%" mkdir "%OUT%"
set FLAGS=-m32 /nologo /std:c++17 /O2 /MT /EHsc /W3 /Brepro /Isrc
set MANIFEST=/MANIFEST:EMBED /MANIFESTINPUT:tools\windows\utf8.manifest
if /i "%~2"=="check" (
  clang-cl %FLAGS% tools\indeo\mw3indeo_check.cpp /Fo"%OUT%\mw3indeo_check.obj" /Fe:"%OUT%\mw3indeo_check.exe" ^
    /link /Brepro %MANIFEST% vfw32.lib shell32.lib || exit /b 1
  echo Built %OUT%\mw3indeo_check.exe
  exit /b 0
)
rc /nologo /fo "%OUT%\mw3indeo.res" tools\indeo\mw3indeo.rc || exit /b 1
clang-cl %FLAGS% tools\indeo\mw3indeo.cpp /Fo"%OUT%\mw3indeo.obj" /Fe:"%OUT%\mw3indeo.exe" ^
  /link /Brepro /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup %MANIFEST% "%OUT%\mw3indeo.res" vfw32.lib shell32.lib || exit /b 1
echo Built %OUT%\mw3indeo.exe
