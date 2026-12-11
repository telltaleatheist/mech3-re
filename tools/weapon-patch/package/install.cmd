@echo off
rem Installs the weapon patch's stand-in IFORCE2.dll in a game folder. See HOW-TO-INSTALL.txt.
rem No parenthesised blocks here, and paths only echoed in quotes: a game folder may be "Program Files (x86)".
setlocal EnableExtensions DisableDelayedExpansion
set "OURS=%~dp0install-files\IFORCE2-standin.dll"
set "ROWS=%~dp0install-files\weapon-rows.txt"
set "FC=%SystemRoot%\System32\fc.exe"
set "CERTUTIL=%SystemRoot%\System32\certutil.exe"
set "FINDSTR=%SystemRoot%\System32\findstr.exe"

if not exist "%OURS%" goto :not_unzipped
if not "%~1"=="" goto :from_argument
set "GAME=%~dp0"
if exist "%~dp0Mech3.exe" goto :have_game
if exist "%~dp0Mech3fixup.exe" goto :have_game
goto :usage
:from_argument
set "GAME=%~f1"
:have_game
if "%GAME:~-1%"=="\" set "GAME=%GAME:~0,-1%"

if not exist "%GAME%\Mech3.exe" if not exist "%GAME%\Mech3fixup.exe" goto :no_exe
if exist "%GAME%\IFORCE2o.dll" goto :installed_before
if not exist "%GAME%\IFORCE2.dll" goto :no_dll
"%FC%" /b "%GAME%\IFORCE2.dll" "%OURS%" >nul 2>&1
if not errorlevel 1 goto :overwritten
call :is_standin
if defined STANDIN goto :overwritten

ren "%GAME%\IFORCE2.dll" IFORCE2o.dll >nul 2>&1
if errorlevel 1 goto :cant_rename
copy /b "%OURS%" "%GAME%\IFORCE2.dll" >nul 2>&1
if errorlevel 1 goto :cant_copy
"%FC%" /b "%GAME%\IFORCE2.dll" "%OURS%" >nul 2>&1
if errorlevel 1 goto :cant_copy

echo Installed in "%GAME%":
echo   Your original IFORCE2.dll is now IFORCE2o.dll. Keep it there: the game needs it.
echo   IFORCE2.dll is now the weapon patch. The game's exe was not changed.
:rows
if exist "%GAME%\weapon-rows.txt" goto :rows_kept
copy /b "%ROWS%" "%GAME%\weapon-rows.txt" >nul 2>&1
if errorlevel 1 goto :cant_rows
echo   weapon-rows.txt is the list of weapons to add. It adds the plain PPC.
goto :done
:rows_kept
echo   weapon-rows.txt was already there, so it was kept as it is.
:done
echo.
echo Start the game the way you always do. Each start writes two lines to weapon-patch.log
echo in the game folder: how many weapons it added or why it added none, and the turrets' PITCH.
echo To undo this, use restore.cmd.
echo.
pause
exit /b 0

:not_unzipped
echo STOPPED: install-files\IFORCE2-standin.dll isn't beside this script.
echo Unzip the whole zip to a folder first, and run install.cmd from there.
goto :failed
:usage
echo Drop your game folder onto install.cmd, or run:
echo   install.cmd "C:\path\to\your\game folder"
echo Nothing was changed.
goto :failed
:no_exe
echo STOPPED: there is no Mech3.exe or Mech3fixup.exe in "%GAME%".
echo That isn't a MechWarrior 3 folder. Nothing was changed.
goto :failed
:installed_before
rem IFORCE2o.dll is the game's original, renamed by an install of this patch: this version, an older one, or neither.
if not exist "%GAME%\IFORCE2.dll" goto :renamed_only
"%FC%" /b "%GAME%\IFORCE2.dll" "%OURS%" >nul 2>&1
if not errorlevel 1 goto :current
for %%F in ("%GAME%\IFORCE2.dll") do set "SIZE=%%~zF"
if "%SIZE%"=="61440" goto :two_originals
call :is_standin
if not defined STANDIN goto :unknown
del "%GAME%\IFORCE2-update.tmp" >nul 2>&1
copy /b "%OURS%" "%GAME%\IFORCE2-update.tmp" >nul 2>&1
if errorlevel 1 goto :cant_update
"%FC%" /b "%GAME%\IFORCE2-update.tmp" "%OURS%" >nul 2>&1
if errorlevel 1 goto :cant_update
move /y "%GAME%\IFORCE2-update.tmp" "%GAME%\IFORCE2.dll" >nul 2>&1
if errorlevel 1 goto :cant_update
"%FC%" /b "%GAME%\IFORCE2.dll" "%OURS%" >nul 2>&1
if errorlevel 1 goto :update_broken
echo Updated in "%GAME%":
echo   IFORCE2.dll was an older version of the weapon patch. It is now this version.
echo   IFORCE2o.dll, your original, was kept as it is. The game's exe was not changed.
goto :rows
:current
echo Nothing to do in "%GAME%":
echo   IFORCE2.dll is already this version of the weapon patch. Nothing was changed.
echo.
pause
exit /b 0
:renamed_only
echo STOPPED: "%GAME%" has IFORCE2o.dll but no IFORCE2.dll.
echo IFORCE2o.dll is most likely the game's original, renamed by this patch. Rename it to IFORCE2.dll
echo by hand, then run this again. Nothing was changed.
goto :failed
:two_originals
echo STOPPED: "%GAME%" has an IFORCE2.dll that looks like the game's own (61,440 bytes),
echo and an IFORCE2o.dll as well, so this can't tell which one is the original. Nothing was changed.
echo If you put the game's IFORCE2.dll back by hand, move IFORCE2o.dll out of the game folder
echo (keep it somewhere safe), then run this again.
goto :failed
:unknown
echo STOPPED: the IFORCE2.dll in "%GAME%" isn't the game's own or any version of this patch,
echo so it was left alone. Another mod may have replaced it. Nothing was changed.
goto :failed
:cant_update
del "%GAME%\IFORCE2-update.tmp" >nul 2>&1
echo STOPPED: couldn't update the weapon patch in "%GAME%".
echo Close the game if it's running. A folder under Program Files may need this run as administrator.
echo Nothing was changed.
goto :failed
:update_broken
echo STOPPED: the new IFORCE2.dll in "%GAME%" didn't copy correctly, so the game may not start.
echo Delete IFORCE2.dll there, rename IFORCE2o.dll to IFORCE2.dll, then run this again.
goto :failed
:no_dll
echo STOPPED: there is no IFORCE2.dll in "%GAME%".
echo The game needs its own IFORCE2.dll: put it back first, then run this again. Nothing was changed.
goto :failed
:overwritten
echo STOPPED: the IFORCE2.dll in "%GAME%" is this weapon patch's file (this version or an older one),
echo and there is no IFORCE2o.dll, so the game's original has been overwritten.
echo The game can't start like this. Put the original back first, from a backup, your disc or a
echo fresh copy of the game: it is 61,440 bytes. Then run this again. Nothing was changed.
goto :failed
:cant_rename
echo STOPPED: couldn't rename IFORCE2.dll in "%GAME%".
echo Close the game if it's running. A folder under Program Files may need this run as administrator.
echo Nothing was changed.
goto :failed
:cant_copy
del "%GAME%\IFORCE2.dll" >nul 2>&1
ren "%GAME%\IFORCE2o.dll" IFORCE2.dll >nul 2>&1
echo STOPPED: couldn't copy the patch into "%GAME%".
echo Your original IFORCE2.dll has been put back. Check that it is there before starting the game.
goto :failed
:cant_rows
echo.
echo PROBLEM: the patch is in, but weapon-rows.txt couldn't be copied, so no weapons will be added.
echo Copy install-files\weapon-rows.txt to "%GAME%" by hand.
goto :failed
:failed
echo.
pause
exit /b 1

:is_standin
rem STANDIN=1 when IFORCE2.dll is a stand-in that a release of this patch shipped, by its sha256: 1.0.0 and 1.0.1, then 1.1.0.
rem Windows 7 and 8 print the hash with spaces. make_zip.py checks that the zip's own stand-in is listed.
set "STANDIN="
"%CERTUTIL%" -hashfile "%GAME%\IFORCE2.dll" SHA256 2>nul | "%FINDSTR%" /i /c:"126ddb4eeca0fe1a0c42ef3b6a8d5cc987f238ea95a3b89abc9796cf5ab022d1" /c:"12 6d db 4e ec a0 fe 1a 0c 42 ef 3b 6a 8d 5c c9 87 f2 38 ea 95 a3 b8 9a bc 97 96 cf 5a b0 22 d1" /c:"7f3533be9b9cd9c8b17d9250b0dc0d4ba05f98e19990e753b83f62ffb6a8253a" /c:"7f 35 33 be 9b 9c d9 c8 b1 7d 92 50 b0 dc 0d 4b a0 5f 98 e1 99 90 e7 53 b8 3f 62 ff b6 a8 25 3a" >nul 2>&1
if not errorlevel 1 set "STANDIN=1"
exit /b 0
