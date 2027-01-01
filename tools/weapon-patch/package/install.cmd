@echo off
rem Installs the weapon patch's stand-in IFORCE2.dll in a game folder. See HOW-TO-INSTALL.txt.
rem No parenthesised blocks here, and paths only echoed in quotes: a game folder may be "Program Files (x86)".
setlocal EnableExtensions DisableDelayedExpansion
set "OURS=%~dp0install-files\IFORCE2-standin.dll"
set "ROWS=%~dp0install-files\weapon-rows.txt"
set "SETTINGS=%~dp0install-files\weapon-patch-settings.txt"
set "SECTIONS=%~dp0install-files\settings"
set "FC=%SystemRoot%\System32\fc.exe"
set "CERTUTIL=%SystemRoot%\System32\certutil.exe"
set "FINDSTR=%SystemRoot%\System32\findstr.exe"

if not exist "%OURS%" goto :not_unzipped
if not exist "%SECTIONS%\ECM_HIDE.txt" goto :not_unzipped
set "WORDS="
for %%F in ("%SECTIONS%\*.txt") do call :word "%%~nF"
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
goto :settings
:rows_kept
echo   weapon-rows.txt was already there, so it was kept as it is.
:settings
if exist "%GAME%\weapon-patch-settings.txt" goto :settings_kept
copy /b "%SETTINGS%" "%GAME%\weapon-patch-settings.txt" >nul 2>&1
if errorlevel 1 goto :cant_settings
echo   weapon-patch-settings.txt holds the patch's settings: %WORDS%. All are off.
goto :done
:settings_kept
call :add_settings
if defined ADD_FAILED goto :cant_add
if defined ADDED goto :settings_added
echo   weapon-patch-settings.txt was already there, so it was kept as it is. It has every setting.
goto :done
:settings_added
echo   weapon-patch-settings.txt was already there, so your settings were kept. Settings it didn't
echo   have were added at its end, off until you turn them on:%ADDED%
:done
echo.
echo Start the game the way you always do. Each start writes to weapon-patch.log in the game folder
echo a line for the weapons it added, or why it added none, one for the turrets' PITCH, and one for
echo each setting saying whether it is on: %WORDS%.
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
if not exist "%GAME%\weapon-patch-settings.txt" goto :current_quiet
call :add_settings
if defined ADD_FAILED goto :cant_add
if not defined ADDED goto :current_quiet
echo Updated in "%GAME%":
echo   IFORCE2.dll is already this version of the weapon patch, so it was left as it is.
goto :settings_added
:current_quiet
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
:cant_add
echo.
echo PROBLEM: the patch is in, but settings this version has couldn't be added to
echo weapon-patch-settings.txt in "%GAME%". It may be read-only. Your settings in it were kept.
echo Each new setting is in install-files\settings, as a file named after it: copy its lines to the end
echo of weapon-patch-settings.txt by hand. Not added:%ADD_FAILED%
goto :failed
:cant_settings
echo.
echo PROBLEM: the patch is in, but weapon-patch-settings.txt couldn't be copied, so its settings stay off.
echo Copy install-files\weapon-patch-settings.txt to "%GAME%" by hand.
goto :failed
:failed
echo.
pause
exit /b 1

:is_standin
rem STANDIN=1 when IFORCE2.dll is a stand-in that a release of this patch shipped, by its sha256: 1.0.0 and 1.0.1, 1.1.0, 1.2.0, 1.3.0, 1.4.0, 1.5.0, 1.6.0, 1.6.1, 1.7.0, 1.7.1, 1.8.0, 1.9.0, 1.9.1, then 1.10.0.
rem Windows 7 and 8 print the hash with spaces. make_zip.py checks that the zip's own stand-in is listed.
set "STANDIN="
"%CERTUTIL%" -hashfile "%GAME%\IFORCE2.dll" SHA256 2>nul | "%FINDSTR%" /i /c:"126ddb4eeca0fe1a0c42ef3b6a8d5cc987f238ea95a3b89abc9796cf5ab022d1" /c:"12 6d db 4e ec a0 fe 1a 0c 42 ef 3b 6a 8d 5c c9 87 f2 38 ea 95 a3 b8 9a bc 97 96 cf 5a b0 22 d1" /c:"7f3533be9b9cd9c8b17d9250b0dc0d4ba05f98e19990e753b83f62ffb6a8253a" /c:"7f 35 33 be 9b 9c d9 c8 b1 7d 92 50 b0 dc 0d 4b a0 5f 98 e1 99 90 e7 53 b8 3f 62 ff b6 a8 25 3a" /c:"7a1969899868c9c76fdbb7e723b10fec3563b268b0cd49f3dbb03fc6c7ea7d52" /c:"7a 19 69 89 98 68 c9 c7 6f db b7 e7 23 b1 0f ec 35 63 b2 68 b0 cd 49 f3 db b0 3f c6 c7 ea 7d 52" /c:"1a3ac000fc8beeb0097d3408bdb14cabd72b7b754c4a0320b66d977c3f352d9c" /c:"1a 3a c0 00 fc 8b ee b0 09 7d 34 08 bd b1 4c ab d7 2b 7b 75 4c 4a 03 20 b6 6d 97 7c 3f 35 2d 9c" /c:"619d1cab094755a87d21ebc67a7e074776d6ad1103c055333e28e85f89b525e8" /c:"61 9d 1c ab 09 47 55 a8 7d 21 eb c6 7a 7e 07 47 76 d6 ad 11 03 c0 55 33 3e 28 e8 5f 89 b5 25 e8" /c:"40a83d5e01406e9ea9b374960d3837318c3f61506ebad602acdd4dbdeeac66b9" /c:"40 a8 3d 5e 01 40 6e 9e a9 b3 74 96 0d 38 37 31 8c 3f 61 50 6e ba d6 02 ac dd 4d bd ee ac 66 b9" /c:"ff9dd9ce5f81d73796c79b5d25bd69ebd8bfba9e7aaed7ade154df0c221577f5" /c:"ff 9d d9 ce 5f 81 d7 37 96 c7 9b 5d 25 bd 69 eb d8 bf ba 9e 7a ae d7 ad e1 54 df 0c 22 15 77 f5" /c:"db0a4b52d6e261cb85278049b66d55a98ed354da9bba0b06c1ece4710dbb064a" /c:"db 0a 4b 52 d6 e2 61 cb 85 27 80 49 b6 6d 55 a9 8e d3 54 da 9b ba 0b 06 c1 ec e4 71 0d bb 06 4a" /c:"a407e78bc2155220c6a86acad27cd7f01a084941e0245a2064132fd88d980d50" /c:"a4 07 e7 8b c2 15 52 20 c6 a8 6a ca d2 7c d7 f0 1a 08 49 41 e0 24 5a 20 64 13 2f d8 8d 98 0d 50" /c:"9b2c9ebc68186a5b44a662b10680cb630836ac0e5e49c638b4393679de5e8fa8" /c:"9b 2c 9e bc 68 18 6a 5b 44 a6 62 b1 06 80 cb 63 08 36 ac 0e 5e 49 c6 38 b4 39 36 79 de 5e 8f a8" /c:"f7acd0ba447f1ba0eeb84648bda165b7063352c76052a7235bb8101638309325" /c:"f7 ac d0 ba 44 7f 1b a0 ee b8 46 48 bd a1 65 b7 06 33 52 c7 60 52 a7 23 5b b8 10 16 38 30 93 25" /c:"44397588327179fbb3166389b43d0ef9a51022a67be7dad9ee1b8edad42e0c2d" /c:"44 39 75 88 32 71 79 fb b3 16 63 89 b4 3d 0e f9 a5 10 22 a6 7b e7 da d9 ee 1b 8e da d4 2e 0c 2d" /c:"a3480d52401944e5737459b982bb59d6b42d6a62ac8f61976dedbe82c7cba4ee" /c:"a3 48 0d 52 40 19 44 e5 73 74 59 b9 82 bb 59 d6 b4 2d 6a 62 ac 8f 61 97 6d ed be 82 c7 cb a4 ee" /c:"a34ab4c6dd9976f4bf0457f01f63212fb0a4b6d4bd556ff8d3ebbbd09b459644" /c:"a3 4a b4 c6 dd 99 76 f4 bf 04 57 f0 1f 63 21 2f b0 a4 b6 d4 bd 55 6f f8 d3 eb bb d0 9b 45 96 44" >nul 2>&1
if not errorlevel 1 set "STANDIN=1"
exit /b 0

:word
rem WORDS lists the settings, one file each in install-files\settings, for the messages.
if defined WORDS set "WORDS=%WORDS%, "
set "WORDS=%WORDS%%~1"
exit /b 0

:add_settings
rem Adds to the game's weapon-patch-settings.txt, at its end, each section whose setting it doesn't name anywhere.
rem Nothing in it is changed or taken out. ADDED lists what was added, ADD_FAILED what couldn't be.
set "ADDED="
set "ADD_FAILED="
for %%F in ("%SECTIONS%\*.txt") do call :add_setting "%%~nF"
exit /b 0

:add_setting
"%FINDSTR%" /i /l /c:"%~1" "%GAME%\weapon-patch-settings.txt" >nul 2>&1
if not errorlevel 1 exit /b 0
if errorlevel 2 goto :add_setting_failed
rem A line end first, should the file's last line have none. The redirections go first: "echo. 2>nul" writes a space.
>>"%GAME%\weapon-patch-settings.txt" 2>nul echo.|| goto :add_setting_failed
type "%SECTIONS%\%~1.txt" >>"%GAME%\weapon-patch-settings.txt" 2>nul || goto :add_setting_failed
set "ADDED=%ADDED% %~1"
exit /b 0
:add_setting_failed
set "ADD_FAILED=%ADD_FAILED% %~1"
exit /b 0
