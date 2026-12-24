; The Windows installer for players (docs/windows.md, Packaging): Inno Setup
; (jrsoftware.org, free), built by tools\windows\package.cmd from the
; package folder it has just made:
;   iscc /DAppVersion=<git describe> /DDist=<the package folder> /O<out dir> tools\windows\installer.iss
; It installs to Program Files\MechWarrior 3 Rebuild with a Start-menu shortcut (a desktop one ticked by default) and an
; uninstaller. MechWarrior 3 alone installs into the family folder (the kit's DESIGN.md, Where a game lives):
; <family root>\MechWarrior 3, by default %LOCALAPPDATA%\Programs\BattleTech\MechWarrior 3 (only for me) or
; %ProgramFiles%\BattleTech\MechWarrior 3 (all users); the game files it copies go in that folder's install\. The
; player's settings, saves and mods live in %APPDATA%\BattleTech\MechWarrior 3, which the uninstaller leaves alone. No
; file of the original game is in the installer.

#ifndef AppVersion
  #define AppVersion "dev"
#endif
#ifndef Dist
  #error Give /DDist=<the package folder> (package.cmd does).
#endif
#ifndef Stem
  ; MW3-Rebuild (the combined package, the name the launcher's updater takes) or Mech3 (MechWarrior 3 alone; its
  ; name before 1.8.3, MW3-alone, means the same)
  #define Stem "MW3-Rebuild"
#endif
#if Stem == "Mech3" || Stem == "MW3-alone"
  #define Alone
#endif
; Those that take an earlier package's programs away, by name and sum, once theirs are in ([Code], RemoveEarlierFiles).
#if defined(Alone) || defined(LauncherOnly)
  #define RemovesEarlier
#endif

; The shortcut's name: BattleTech for the combined package, which holds more than MW3 (2026-11-20), its
; comment naming the games for the Start menu's search; MW3 alone keeps its own name.
#ifdef Alone
  #define Shortcut "MechWarrior 3"
  #define ShortcutComment "MechWarrior 3, rebuilt"
#else
  #define Shortcut "BattleTech"
  #define ShortcutComment "MechWarrior 3, Pirate's Moon and MechWarrior 1, rebuilt"
#endif

; The two AppIds (without braces): /DSharedAppId= and /DAloneAppId= replace them only for the Windows install checks,
; so a check never touches a player's own registration (docs/windows.md, Packaging).
#ifndef SharedAppId
  #define SharedAppId "920C98A6-550D-41A3-839E-540B93B8F40D"
#endif
#ifndef AloneAppId
  #define AloneAppId "8C7000EA-0732-4C93-ACD2-A39F84FC8CCD"
#endif
; Inno's AppId spells a leading { as {{; the old registration's key name ([Code]). Here, as an inline {#...} ends at
; its first }.
#define AloneAppIdSetting "{{" + AloneAppId + "}"
#define SharedAppIdSetting "{{" + SharedAppId + "}"
#define SharedKeyName "{" + SharedAppId + "}_is1"
#define AloneKeyName "{" + AloneAppId + "}_is1"
; Pirate's Moon's and MechWarrior 1 Remake's own Setups (RemoveEarlierFiles); /D only for the install checks, as above.
#ifndef PmAppId
  #define PmAppId "797310CA-3FB8-4FBB-8D21-47E588714765"
#endif
#ifndef Mw1AppId
  #define Mw1AppId "C33F5AC5-1EFA-4952-81EA-A76A9A48AF28"
#endif
#define PmKeyName "{" + PmAppId + "}_is1"
#define Mw1KeyName "{" + Mw1AppId + "}_is1"

[Setup]
; The same AppId every version: a new installer upgrades the old install in place. MechWarrior 3 alone has its own
; (2026-11-28), so it and the launcher's Setup no longer install over each other; mw3.exe is its program, and an
; earlier MechWarrior 3 alone (the shared AppId, before 1.8.3) is replaced in its own folder ([Code] below).
#ifdef Alone
AppId={#AloneAppIdSetting}
AppName=MechWarrior 3
; Not append (Inno's default): an update's list would keep every earlier Setup's entries. What this list then lacks is
; removed by [Code], RemoveEarlierNames and RemoveOurLeftovers (docs/windows.md, Uninstalling).
UninstallLogMode=overwrite
AppVerName=MechWarrior 3 {#AppVersion}
DefaultDirName={code:AloneDir}
; The folder [Code] gives, never Inno's own memory of the last one: an old default moves (AloneDir).
UsePreviousAppDir=no
DefaultGroupName=MechWarrior 3
UninstallDisplayName=MechWarrior 3
  #define Program "mw3.exe"
#else
AppId={#SharedAppIdSetting}
AppName=MechWarrior 3 Rebuild
AppVerName=MechWarrior 3 Rebuild {#AppVersion}
DefaultDirName={autopf}\MechWarrior 3 Rebuild
DefaultGroupName=MechWarrior 3 Rebuild
UninstallDisplayName=MechWarrior 3 Rebuild
  #define Program "mw3launcher.exe"
#endif
AppVersion={#AppVersion}
AppPublisher=MechWarrior 3 Rebuild (a fan project)
AppComments=A rebuild of MechWarrior 3's program; it needs your own copy of the game.
; The folder page every time, an upgrade's too (the default hides it there),
; offering the folder already installed to.
DisableDirPage=no
DisableProgramGroupPage=yes
#ifdef Alone
; Only for me by default (the user's own Programs folder), all users an option; an install of this AppId keeps its
; own mode (UsePreviousPrivileges), and an earlier one under the launcher's AppId too ([Code], InitializeSetup).
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
#else
; Program Files needs administrator rights; a player without them can pick
; "only for me" (the user's own Programs folder) in the first dialog.
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
#endif
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=mw3.ico
UninstallDisplayIcon={app}\{#Program}
OutputBaseFilename={#Stem}-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
#if FileExists(AddBackslash(Dist) + "LICENSE.txt")
LicenseFile={#Dist}\LICENSE.txt
#endif

[Tasks]
#ifdef Alone
; Replacing an earlier MechWarrior 3 alone ([Code]), its own choice: no desktop icon when it had none.
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Check: KeepDesktopIcon
#else
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
#endif

[Files]
; Never portable: the zip's portable.txt (and any user-data) stays out of the Setup (rekit/portable.h).
; The program last, so a Setup stopped part way (a shutdown) leaves the old game, which updates again
; (docs/windows.md, A Setup stopped part way). A file MechWarrior 3 alone drops goes in RemoveEarlierFiles, by name.
#ifdef Alone
Source: "{#Dist}\*"; DestDir: "{app}"; Excludes: "\portable.txt,\user-data,\mw3.exe"; Flags: ignoreversion recursesubdirs createallsubdirs; BeforeInstall: MarkEarly
#else
Source: "{#Dist}\*"; DestDir: "{app}"; Excludes: "\portable.txt,\user-data,\{#Program}"; Flags: ignoreversion recursesubdirs createallsubdirs
#endif
Source: "{#Dist}\{#Program}"; DestDir: "{app}"; Flags: ignoreversion
#ifdef RemovesEarlier
; The files earlier Setups installed, by name and sum, for an old install with no record ([Code], ClearOldInstall), and
; for RemoveEarlierFiles.
Source: "..\package\known-files.txt"; DestDir: "{tmp}"; Flags: dontcopy
#endif

#ifdef Alone
[Dirs]
; The game files' folder. For all users every user's game copies into it, so every user may write it; the game
; loads no code from it (DESIGN.md, The family folder). The converted movies and a disc's music beside it
; (media_dir) the same (docs/upgrade-audit.md, gap 2). Uninstall removes each only when empty: what the game wrote
; there (the player's copied game files, movies, music) keeps it, and an empty one is not left behind.
Name: "{app}\install"; Permissions: users-modify; Flags: uninsneveruninstall; Check: IsAdminInstallMode
Name: "{app}\video"; Permissions: users-modify; Flags: uninsneveruninstall; Check: IsAdminInstallMode
Name: "{app}\music"; Permissions: users-modify; Flags: uninsneveruninstall; Check: IsAdminInstallMode
#endif

#if !defined(Alone) && !defined(LauncherOnly)
[InstallDelete]
; An earlier version's shortcuts, named MechWarrior 3 before the combined package became BattleTech.
Type: files; Name: "{autoprograms}\MechWarrior 3.lnk"
Type: files; Name: "{autodesktop}\MechWarrior 3.lnk"
#endif

[Icons]
; The launcher is the shortcut (mw3.exe beside it has none; 2026-11-02, launcher.md); MechWarrior 3 alone's is mw3.exe.
Name: "{autoprograms}\{#Shortcut}"; Filename: "{app}\{#Program}"; WorkingDir: "{app}"; Comment: "{#ShortcutComment}"
Name: "{autoprograms}\MechWarrior 3 Rebuild - Read me"; Filename: "{app}\README.txt"
Name: "{autodesktop}\{#Shortcut}"; Filename: "{app}\{#Program}"; WorkingDir: "{app}"; Comment: "{#ShortcutComment}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Program}"; Description: "{cm:LaunchProgram,{#Shortcut}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Only what the installer put in {app}; %APPDATA%\BattleTech\MechWarrior 3 stays.
Type: dirifempty; Name: "{app}"

[Messages]
#ifdef Alone
UninstalledAll=%1 was removed from your computer.%n%nYour settings, pilots and saved games are kept in %APPDATA%\BattleTech\MechWarrior 3, and the game files copied from your disc or download in the install folder beside where the game was. Delete those folders to remove them too.
#else
UninstalledAll=%1 was removed from your computer.%n%nYour settings, pilots and saved games, and any MechWarrior 3 installed from your disc, are kept in %APPDATA%\BattleTech\MechWarrior 3. Delete that folder to remove them too.
#endif

#ifdef RemovesEarlier
[Code]
#endif
#ifdef Alone
// The family folder (the kit's DESIGN.md, Where a game lives, 2026-11-28). An earlier MechWarrior 3 alone (1.8.2 and
// before) was registered under the launcher's AppId, for all users, in Program Files\MechWarrior 3 Rebuild (its old
// default). Its folder holds mw3.exe and no mw3pm.exe (the launcher's own install has no mw3.exe; the old combined
// package had mw3pm.exe). One copy and one registration stay:
// - run silently with no /DIR (an earlier kit's in-game update, which restarts the old path): installed in place;
// - in a folder the player picked: installed in place;
// - in the old default, run by the player: installed into the family folder, then its uninstaller removes its own
//   files there (the folder goes only when empty), and the shortcuts and pins it took are made again.
// Its scope is kept: found for all users in an only-for-me run, this Setup starts itself again with /ALLUSERS.
const
  OldKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#SharedKeyName}';
  OldDefaultName = 'MechWarrior 3 Rebuild';
  GameName = 'MechWarrior 3';
  GameKey = 'mw3';
  Mark = 'rebuild-game-folder.txt';
  MarkWords = '# A game''s folder, made by a rebuild''s launcher or the game''s setup: its program and its game files.';
  RootRecord = '{userappdata}\BattleTech\battletech-root.txt';
var
  FolderPassed: String;  { the folder NextButtonClick's check let through }
  EarlyMark, EarlyRootHad, Installed: Boolean;  { MarkEarly }
  OldDir, OldUninstaller, OldTasks: String;
  OldRoot: Integer;
  OldInPlace: Boolean;  { decided when the install starts: the folder picked is the earlier copy's }
  OwnPrev: String;      { this AppId's own earlier folder (its mode is this run's: UsePreviousPrivileges) }
  Notes: String;

#endif
#ifdef RemovesEarlier
procedure Say(const S: String);
begin
  Log('MechWarrior 3 Setup: ' + S);
end;

{ --- Two self-contained pieces every game's Setup shares (2026-11-28: the same in MW3, PM, MW1 Rebuild, Inception,
  Revenge); copy them as they are. --- }

{ A UTF-8 file's text (the kit writes its records UTF-8 without a BOM). LoadStringFromFile hands over the bytes as an
  AnsiString, and UTF8Decode took them through the ANSI code page first, so every letter outside it became "?". Here
  Windows decodes the bytes themselves. False (Text '') when the file can't be read or isn't UTF-8; a BOM is dropped. }
function MultiByteToWideChar(CodePage, Flags: Cardinal; const Src: AnsiString; SrcLen: Integer; Dst: String; DstLen: Integer): Integer;
  external 'MultiByteToWideChar@kernel32.dll stdcall';

function ReadUtf8File(const Path: String; var Text: String): Boolean;
var
  Raw: AnsiString;
  N: Integer;
begin
  Text := '';
  Result := False;
  if not LoadStringFromFile(Path, Raw) then exit;
  if Length(Raw) = 0 then begin
    Result := True;
    exit;
  end;
  N := MultiByteToWideChar(65001, 8, Raw, Length(Raw), Text, 0);  { CP_UTF8, MB_ERR_INVALID_CHARS }
  if N <= 0 then exit;
  SetLength(Text, N);
  if MultiByteToWideChar(65001, 8, Raw, Length(Raw), Text, N) <> N then begin
    Text := '';
    exit;
  end;
  if Ord(Text[1]) = $FEFF then Delete(Text, 1, 1);
  Result := True;
end;

{ S without spaces, tabs and line ends at either end, by index: Inno's Trim takes text through the ANSI code page, so a
  path's letters outside it became '?' (bt dev 2, case 3c). Use it, never Trim, on anything that can hold a path. }
function TrimText(const S: String): String;
var
  A, B: Integer;
begin
  A := 1;
  B := Length(S);
  while (A <= B) and ((S[A] = ' ') or (S[A] = #9) or (S[A] = #13) or (S[A] = #10)) do A := A + 1;
  while (B >= A) and ((S[B] = ' ') or (S[B] = #9) or (S[B] = #13) or (S[B] = #10)) do B := B - 1;
  Result := Copy(S, A, B - A + 1);
end;

#endif
#ifdef Alone
{ Whether Dir is a whole folder path Windows takes: a drive's (X:\...) or a share's (\\server\share...), no control
  character and none of < > " | ? *, and no colon past the drive's. }
function UsableFolderPath(const Dir: String): Boolean;
var
  I: Integer;
  C: Char;
begin
  Result := False;
  if Length(Dir) < 3 then exit;
  { Each character compared as itself: Pos(C, '...') takes a Char through the ANSI code page, so a letter outside it
    (日, Cyrillic on a Western one) became '?' and matched (bt dev 2, case 3c). }
  C := Dir[1];
  if not (((Copy(Dir, 2, 2) = ':\') and (((Ord(C) >= Ord('A')) and (Ord(C) <= Ord('Z'))) or ((Ord(C) >= Ord('a')) and (Ord(C) <= Ord('z'))))) or
          (Copy(Dir, 1, 2) = '\\')) then exit;
  for I := 1 to Length(Dir) do begin
    C := Dir[I];
    if (Ord(C) < 32) or (C = '<') or (C = '>') or (C = '"') or (C = '|') or (C = '?') or (C = '*') or ((C = ':') and (I <> 2)) then exit;
  end;
  Result := True;
end;

{ One copy per AppId: Inno reads only this run's own registry root (HKA), so a run the other way (for everyone when it
  is installed for just this user, or the reverse) would install a second copy with a second Apps entry. Refused with
  plain words (a box, unless silent; always logged) while that copy's folder is there. True: refused, stop. }
function RefuseOtherScope(const Game, KeyName: String): Boolean;
var
  Key, Dir, Now_, Then_: String;
  Found: Boolean;
begin
  Result := False;
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + KeyName;
  if IsAdminInstallMode then
    Found := RegQueryStringValue(HKCU, Key, 'Inno Setup: App Path', Dir)
  else begin
    Found := IsWin64 and RegQueryStringValue(HKLM64, Key, 'Inno Setup: App Path', Dir);
    if not Found then Found := RegQueryStringValue(HKLM32, Key, 'Inno Setup: App Path', Dir);
  end;
  if not Found or (Dir = '') then exit;
  Dir := RemoveBackslashUnlessRoot(Dir);
  if IsAdminInstallMode then begin
    Then_ := 'just you';
    Now_ := 'everyone on this computer';
  end else begin
    Then_ := 'everyone on this computer';
    Now_ := 'just you';
  end;
  if not DirExists(Dir) then begin
    Log(Game + ' Setup: a registration for ' + Then_ + ' names ' + Dir + ', which is not there: not a copy, installed for ' + Now_);
    exit;
  end;
  Log(Game + ' Setup: already installed for ' + Then_ + ' in ' + Dir + ': this run for ' + Now_ + ' refused');
  if not WizardSilent then
    MsgBox(Game + ' is already installed for ' + Then_ + ', in ' + Dir + '.' + #13#10#13#10 +
           'Uninstall it first (Settings, Apps), or run this Setup again and install it for ' + Then_ + '.', mbError, MB_OK);
  Result := True;
end;

{ --- end of the shared pieces --- }

procedure Note(const S: String);
begin
  Say(S);
  if Notes <> '' then Notes := Notes + #13#10#13#10;
  Notes := Notes + S;
end;

function ReadOld(Root: Integer): Boolean;
var
  Loc, Un: String;
begin
  Result := False;
  if not (RegQueryStringValue(Root, OldKey, 'InstallLocation', Loc) and RegQueryStringValue(Root, OldKey, 'UninstallString', Un)) then exit;
  Loc := RemoveBackslashUnlessRoot(Loc);
  if not FileExists(AddBackslash(Loc) + 'mw3.exe') or FileExists(AddBackslash(Loc) + 'mw3pm.exe') then begin
    Say('the launcher''s earlier registration (' + Loc + ') is not MechWarrior 3 alone: left alone');
    exit;
  end;
  OldDir := Loc;
  OldRoot := Root;
  OldUninstaller := RemoveQuotes(Un);
  if not RegQueryStringValue(Root, OldKey, 'Inno Setup: Selected Tasks', OldTasks) then OldTasks := '';
  Result := True;
end;

{ An earlier Setup's default folder: MechWarrior 3 Rebuild under Program Files, Program Files (x86) or the user's
  Programs folder (the kit's UpdateSource::old_defaults reads the same three). }
function IsOldDefault(const Dir: String): Boolean;
var
  Up: String;
begin
  Up := ExtractFileDir(Dir);
  Result := (Dir <> '') and (CompareText(ExtractFileName(Dir), OldDefaultName) = 0) and
            ((CompareText(Up, ExpandConstant('{commonpf64}')) = 0) or (CompareText(Up, ExpandConstant('{commonpf32}')) = 0) or
             (CompareText(Up, ExpandConstant('{userpf}')) = 0));
end;

function OldIsDefault(): Boolean;
begin
  Result := IsOldDefault(OldDir);
end;

function Quoted(const S: String): String;
begin
  if Pos(' ', S) > 0 then Result := '"' + S + '"' else Result := S;
end;

function InitializeSetup(): Boolean;
var
  I, Code: Integer;
  Params: String;
begin
  Result := True;
  if RefuseOtherScope(GameName, '{#AloneKeyName}') then begin
    Result := False;
    exit;
  end;
  if not RegQueryStringValue(HKA, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AloneKeyName}', 'Inno Setup: App Path', OwnPrev) then
    OwnPrev := '';
  OwnPrev := RemoveBackslashUnlessRoot(OwnPrev);
  if OwnPrev <> '' then Say('this game''s earlier folder: ' + OwnPrev);
  if not ReadOld(HKLM64) then if not ReadOld(HKLM32) then if not ReadOld(HKCU) then begin
    Say('no earlier MechWarrior 3 alone');
    exit;
  end;
  Say('an earlier MechWarrior 3 alone in ' + OldDir);
  if IsAdminInstallMode or (OldRoot = HKCU) then exit;
  { Installed for all users, run only for me: the same Setup again for all users (one prompt), never a second copy.
    Its own scope switches are left out and /ALLUSERS goes last: Inno takes the last one, so a run with /CURRENTUSER
    (the kit's update of a per-user copy) would start a per-user child that asks again, a prompt each time. }
  Params := '';
  for I := 1 to ParamCount do
    if (CompareText(ParamStr(I), '/CURRENTUSER') <> 0) and (CompareText(ParamStr(I), '/ALLUSERS') <> 0) then
      Params := Params + Quoted(ParamStr(I)) + ' ';
  Params := Params + '/ALLUSERS';
  if not WizardSilent then
    MsgBox('MechWarrior 3 is installed for all users of this computer. This Setup updates it there, so Windows asks for permission next.', mbInformation, MB_OK);
  Say('the earlier copy is for all users: this Setup again with ' + Params);
  if not ShellExec('runas', ExpandConstant('{srcexe}'), Params, '', SW_SHOWNORMAL, ewNoWait, Code) then begin
    if not WizardSilent then
      MsgBox('MechWarrior 3 was not updated: it is installed for all users, which needs administrator rights (' + SysErrorMessage(Code) + ').', mbError, MB_OK);
    Say('not started for all users: ' + SysErrorMessage(Code));
  end;
  Result := False;
end;

function KeepDesktopIcon(): Boolean;
begin
  Result := (OldDir = '') or (Pos('desktopicon', Lowercase(OldTasks)) > 0);
end;

{ The recorded family folder, or '' (none, unreadable, or the other install mode's: an only-for-me install never
  defaults into an all-users folder, nor an all-users one into a user's). }
function RecordedRoot(): String;
var
  Text: String;
  Lines: TStringList;
  I: Integer;
  Root, Scope: String;
begin
  Result := '';
  if not FileExists(ExpandConstant(RootRecord)) then exit;
  if not ReadUtf8File(ExpandConstant(RootRecord), Text) then begin
    Say('the family folder record ' + ExpandConstant(RootRecord) + ' could not be read as UTF-8 text: the default folder is used');
    exit;
  end;
  Lines := TStringList.Create;
  try
    Lines.Text := Text;
    for I := 0 to Lines.Count - 1 do begin
      if Pos('root=', Lines[I]) = 1 then Root := TrimText(Copy(Lines[I], 6, MaxInt));
      if Pos('scope=', Lines[I]) = 1 then Scope := TrimText(Copy(Lines[I], 7, MaxInt));
    end;
  finally
    Lines.Free;
  end;
  if Root = '' then exit;
  if not UsableFolderPath(Root) then begin
    Say('the recorded family folder "' + Root + '" is not a folder Windows takes: the default folder is used');
    exit;
  end;
  if ((Scope = 'all') and not IsAdminInstallMode) or ((Scope = 'user') and IsAdminInstallMode) then begin
    Say('the recorded family folder ' + Root + ' is for ' + Scope + ' users: not this install mode''s');
    exit;
  end;
  Result := RemoveBackslash(Root);
end;

function AloneDir(Param: String): String;
var
  Root: String;
begin
  if (OwnPrev <> '') and (WizardSilent or not IsOldDefault(OwnPrev)) then begin
    Result := OwnPrev;
    exit;
  end;
  if (OwnPrev = '') and (OldDir <> '') and (WizardSilent or not OldIsDefault()) then begin
    Result := OldDir;
    if WizardSilent then Say('run silently over the earlier copy: installed in place, ' + OldDir)
    else Say('the earlier copy''s folder was the player''s choice: installed in place, ' + OldDir);
    exit;
  end;
  Root := RecordedRoot();
  if Root = '' then Root := ExpandConstant('{autopf}\BattleTech') else Say('the recorded family folder: ' + Root);
  Result := AddBackslash(Root) + GameName;
  if OwnPrev <> '' then Say('this game''s earlier folder is an old default, ' + OwnPrev + ': it moves to ' + Result)
  else if OldDir <> '' then Say('the earlier copy is in its old default, ' + OldDir + ': it moves to ' + Result);
end;

function MarkedForUs(const Dir: String): Boolean;
var
  Lines: TArrayOfString;
  I: Integer;
begin
  Result := False;
  if not LoadStringsFromFile(AddBackslash(Dir) + Mark, Lines) then exit;
  for I := 0 to GetArrayLength(Lines) - 1 do
    if TrimText(Lines[I]) = 'game=' + GameKey then Result := True;
end;

{ Dir holds nothing but our mark (no file or folder besides it). }
function OnlyMarkLeft(const Dir: String): Boolean;
var
  F: TFindRec;
begin
  Result := True;
  if FindFirst(AddBackslash(Dir) + '*', F) then
    try
      repeat
        if (F.Name <> '.') and (F.Name <> '..') and (CompareText(F.Name, Mark) <> 0) then begin
          Result := False;
          break;
        end;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
end;

function HoldsAnything(const Dir: String): Boolean;
var
  F: TFindRec;
begin
  Result := False;
  if not FindFirst(AddBackslash(Dir) + '*', F) then exit;
  try
    repeat
      if (F.Name <> '.') and (F.Name <> '..') then Result := True;
    until Result or not FindNext(F);
  finally
    FindClose(F);
  end;
end;

{ Never into a folder holding someone else's files: the original game's own folder is often called MechWarrior 3. }
function NextButtonClick(CurPageID: Integer): Boolean;
var
  Dir: String;
begin
  Result := True;
  if CurPageID <> wpSelectDir then exit;
  Dir := RemoveBackslashUnlessRoot(WizardDirValue());
  if (CompareText(Dir, OldDir) = 0) or (CompareText(Dir, OwnPrev) = 0) or MarkedForUs(Dir) or not HoldsAnything(Dir) then begin
    FolderPassed := Dir;
    exit;
  end;
  { Logged, and a box a silent run (/SUPPRESSMSGBOXES) answers itself: a plain MsgBox waited for ever under /VERYSILENT
    with /DIR at such a folder (bt dev 2, case 7a). Result False ends that run with an error. }
  Say('refused: ' + Dir + ' already holds files that are not this game''s');
  SuppressibleMsgBox(Dir + ' already holds files that are not this game''s (perhaps the original MechWarrior 3). Pick another folder, or an empty one; ' +
                     ExpandConstant('{autopf}\BattleTech\') + GameName + ' is the usual one.', mbError, MB_OK, IDOK);
  Result := False;
end;

procedure RunOldUninstaller();
var
  Code, I: Integer;
begin
  Exec(OldUninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code);
  { Inno's uninstaller goes on from a copy of itself: waited for until its registration and unins*.exe are gone. }
  for I := 1 to 240 do begin
    if not RegKeyExists(OldRoot, OldKey) and not FileExists(OldUninstaller) then break;
    Sleep(250);
  end;
end;

// In place, the earlier copy goes first (its folder is this install's); a move removes it once this one is in.
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  OldInPlace := (OldDir <> '') and (CompareText(RemoveBackslashUnlessRoot(WizardDirValue()), OldDir) = 0);
  if not OldInPlace or not FileExists(OldUninstaller) then exit;
  RunOldUninstaller();
  if RegKeyExists(OldRoot, OldKey) then
    Result := 'The earlier MechWarrior 3 Rebuild could not be removed. Uninstall it in Settings, Apps, then run this Setup again.'
  else begin
    Sleep(1000);
    Say('the earlier MechWarrior 3 alone was removed (installed in place)');
  end;
end;

{ A shortcut pointed elsewhere only when it goes exactly to From. }
procedure Repoint(const Lnk, From, To_: String);
var
  Shell, S: Variant;
begin
  if not FileExists(Lnk) then exit;
  try
    Shell := CreateOleObject('WScript.Shell');
    S := Shell.CreateShortcut(Lnk);
    if CompareText(S.TargetPath, From) <> 0 then exit;
    S.TargetPath := To_;
    S.WorkingDirectory := ExtractFileDir(To_);
    S.Save;
    Say('shortcut ' + Lnk + ' now goes to ' + To_);
  except
    Say('shortcut ' + Lnk + ' could not be changed: ' + GetExceptionMessage);
  end;
end;

procedure RepointPins(const From, To_: String);
var
  Dir: String;
  F: TFindRec;
begin
  Dir := ExpandConstant('{userappdata}\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar');
  if FindFirst(Dir + '\*.lnk', F) then begin
    try
      repeat
        Repoint(Dir + '\' + F.Name, From, To_);
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  end;
end;

{ The earlier copy in its old default, removed once this install is in: its own uninstaller (its own files only), then
  the shortcuts of the same names it took made again and the taskbar pins to it pointed here. }
procedure MoveFromOld();
var
  App, Exe: String;
begin
  App := RemoveBackslash(ExpandConstant('{app}'));
  Exe := App + '\mw3.exe';
  if not FileExists(OldUninstaller) then begin
    Note('The earlier MechWarrior 3 in ' + OldDir + ' has no uninstaller; it was left there.');
    exit;
  end;
  Say('removing the earlier copy from its old default: ' + OldUninstaller);
  RunOldUninstaller();
  if RegKeyExists(OldRoot, OldKey) then begin
    Note('The earlier MechWarrior 3 in ' + OldDir + ' could not be removed; remove it in Settings > Apps.');
    exit;
  end;
  if DirExists(OldDir) then Say(OldDir + ' still holds files that were not the program''s: left there');
  if not FileExists(ExpandConstant('{autoprograms}\{#Shortcut}.lnk')) then
    CreateShellLink(ExpandConstant('{autoprograms}\{#Shortcut}.lnk'), '{#ShortcutComment}', Exe, '', App, '', 0, SW_SHOWNORMAL);
  if not FileExists(ExpandConstant('{autoprograms}\MechWarrior 3 Rebuild - Read me.lnk')) then
    CreateShellLink(ExpandConstant('{autoprograms}\MechWarrior 3 Rebuild - Read me.lnk'), '', App + '\README.txt', '', App, '', 0, SW_SHOWNORMAL);
  if WizardIsTaskSelected('desktopicon') and not FileExists(ExpandConstant('{autodesktop}\{#Shortcut}.lnk')) then
    CreateShellLink(ExpandConstant('{autodesktop}\{#Shortcut}.lnk'), '{#ShortcutComment}', Exe, '', App, '', 0, SW_SHOWNORMAL);
  RepointPins(OldDir + '\mw3.exe', Exe);
  RepointPins(OldDir + '\mw3launcher.exe', Exe);
  Say('the earlier copy moved: ' + OldDir + ' -> ' + App);
end;

function MarkFolder(const Dir: String): Boolean;
var
  Lines: TArrayOfString;
begin
  SetArrayLength(Lines, 2);
  Lines[0] := MarkWords;
  Lines[1] := 'game=' + GameKey;
  Result := SaveStringsToUTF8FileWithoutBOM(AddBackslash(Dir) + Mark, Lines, False);
end;

#endif
#ifdef RemovesEarlier
{ A segment Windows reads as the folder itself or its parent: made only of dots, spaces and tabs (".", "..", "...",
  ". .", "..<tab>": Win32 drops a segment's trailing dots and spaces), or empty. }
function DotsOnly(const Part: String): Boolean;
var
  I: Integer;
begin
  Result := True;
  for I := 1 to Length(Part) do
    if (Part[I] <> '.') and (Part[I] <> ' ') and (Part[I] <> #9) then Result := False;
end;

{ A path from rebuild-files.sha256 that stays inside its folder: relative ('/' made '\'), no drive, UNC or leading
  separator, no ':' anywhere (a drive or an alternate stream), no segment of dots alone (DotsOnly). The list is in a folder others may have
  written (an all-users copy), so a crafted line never reaches outside it; a refused one is logged as skipped. }
function SafeRel(var Rel: String): Boolean;
var
  Rest, Part: String;
  I: Integer;
begin
  StringChangeEx(Rel, '/', '\', True);
  Result := (Rel <> '') and (Rel[1] <> '\') and (Pos(':', Rel) = 0);
  Rest := Rel + '\';
  while Result and (Rest <> '') do begin
    I := Pos('\', Rest);
    Part := Copy(Rest, 1, I - 1);
    Rest := Copy(Rest, I + 1, MaxInt);
    if DotsOnly(Part) then Result := False;
  end;
  if not Result then Say('skipped a line of rebuild-files.sha256 that leaves its folder: ' + Rel);
end;

#endif
#ifdef Alone
// Old installs no uninstaller points to (re-kit docs/plan-old-installs.md; the kit's clear_old_installs at the
// game's start is the same rule). A folder is cleared only when it is not this install's, not a registered
// InstallLocation of either AppId, a real folder (never a link or junction), and holds Inno's unins000.dat or .exe: a
// zip copy, our mark alone or the player's folder never qualifies. Only what we shipped there goes, each file only while
// its SHA-256 is the one we shipped: the lines of its rebuild-files.sha256, else (a Setup from before the record, MW3
// before 1.8.0) the known-files table (tools/package/known-files.txt: every name and sum any earlier zip held). Never a
// file in install\, music\ or video\ (the player's game files, rips and movies). A changed or unknown file stays and is
// said on the finish page; a folder cleared whole is said in the log only.
#endif
#ifdef RemovesEarlier
function IsLinkOrJunction(const Dir: String): Boolean;
var
  F: TFindRec;
begin
  Result := True;
  if not FindFirst(RemoveBackslash(Dir), F) then exit;
  try
    Result := (F.Attributes and $400) <> 0;  // FILE_ATTRIBUTE_REPARSE_POINT
  finally
    FindClose(F);
  end;
end;

function IsRegisteredAt(const Dir, KeyName: String): Boolean;
var
  Key, Loc: String;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + KeyName;
  Result := False;
  if RegQueryStringValue(HKCU, Key, 'InstallLocation', Loc) and (CompareText(RemoveBackslash(Loc), Dir) = 0) then Result := True;
  if RegQueryStringValue(HKLM32, Key, 'InstallLocation', Loc) and (CompareText(RemoveBackslash(Loc), Dir) = 0) then Result := True;
  if IsWin64 and RegQueryStringValue(HKLM64, Key, 'InstallLocation', Loc) and (CompareText(RemoveBackslash(Loc), Dir) = 0) then Result := True;
end;

#endif
#ifdef Alone
// Where earlier Setups' folders are looked for: Program Files (64- and 32-bit) or the user's Programs ('pf64', 'pf32',
// 'userpf'). A Setup twin (a stand-in AppId) looks only under /DOldInstallsRoot=<scratch>\<kind>, and nowhere
// without it, so a check never touches a real install; '' is none.
function OldParent(const Kind: String): String;
begin
#if AloneAppId == "8C7000EA-0732-4C93-ACD2-A39F84FC8CCD"
  if Kind = 'pf64' then Result := ExpandConstant('{commonpf64}')
  else if Kind = 'pf32' then Result := ExpandConstant('{commonpf32}')
  else Result := ExpandConstant('{userpf}');
#else
  #ifdef OldInstallsRoot
  Result := '{#OldInstallsRoot}\' + Kind;
  #else
  Result := '';
  #endif
#endif
end;

// Proven: the folder this AppId's own registration named before this install (its Setup's, uninstaller or not).
function IsOldInstall(const Dir: String; Proven: Boolean): Boolean;
begin
  Result := DirExists(Dir) and (CompareText(Dir, RemoveBackslash(ExpandConstant('{app}'))) <> 0) and
            not IsRegisteredAt(Dir, '{#AloneKeyName}') and not IsRegisteredAt(Dir, '{#SharedKeyName}') and
            not IsRegisteredAt(Dir, '{8C7000EA-0732-4C93-ACD2-A39F84FC8CCD}_is1') and not IsRegisteredAt(Dir, '{920C98A6-550D-41A3-839E-540B93B8F40D}_is1') and
            not IsLinkOrJunction(Dir) and
            (Proven or FileExists(AddBackslash(Dir) + 'unins000.dat') or FileExists(AddBackslash(Dir) + 'unins000.exe'));
end;

// install\, music\, video\: never followed.
function PlayersPart(const Rel: String): Boolean;
var
  First: String;
begin
  First := Rel;
  if Pos('\', First) > 0 then First := Copy(First, 1, Pos('\', First) - 1);
  Result := (CompareText(First, 'install') = 0) or (CompareText(First, 'music') = 0) or (CompareText(First, 'video') = 0);
end;

#endif
#ifdef RemovesEarlier
function SumOf(const Path: String): String;
begin
  Result := '';
  try
    Result := Lowercase(GetSHA256OfFile(Path));
  except
    Result := '';
  end;
end;

// Rel in Dir when its sum is Sum: 1 removed (then the folders it leaves empty), 2 ours but not removable (no rights),
// 0 not ours, not there, or reached through a link (never followed).
function RemoveIfOurs(const Dir, Rel, Sum: String): Integer;
var
  Path, Up: String;
begin
  Result := 0;
  Path := AddBackslash(Dir) + Rel;
  if not FileExists(Path) or IsLinkOrJunction(Path) then exit;
  Up := ExtractFileDir(Path);
  while Length(Up) > Length(Dir) do begin
    if IsLinkOrJunction(Up) then begin
      Say(Rel + ': reached through a link, not followed');
      exit;
    end;
    Up := ExtractFileDir(Up);
  end;
  if SumOf(Path) <> Lowercase(Sum) then exit;
  if not DeleteFile(Path) then begin
    Result := 2;
    exit;
  end;
  Result := 1;
  Up := ExtractFileDir(Path);
  while (Length(Up) > Length(Dir)) and RemoveDir(Up) do Up := ExtractFileDir(Up);
end;

#endif
#ifdef Alone
procedure ClearOldInstall(const Dir: String; Proven: Boolean);
var
  Text, Rel, Sum, Kept: String;
  Lines, Done: TStringList;
  I, Gone, Stayed, Refused: Integer;
  ByTable: Boolean;
begin
  if not IsOldInstall(Dir, Proven) then exit;
  Gone := 0;
  Stayed := 0;
  Refused := 0;
  Kept := '';
  // A record there that can't be read (no rights, or not UTF-8): left, never taken for a record-less release.
  if FileExists(AddBackslash(Dir) + 'rebuild-files.sha256') and not ReadUtf8File(AddBackslash(Dir) + 'rebuild-files.sha256', Text) then begin
    Note('The earlier ' + 'MechWarrior 3' + ' folder ' + Dir + ' could not be read; it was left there.');
    exit;
  end;
  ByTable := not FileExists(AddBackslash(Dir) + 'rebuild-files.sha256');
  if ByTable then begin
    ExtractTemporaryFile('known-files.txt');
    if not ReadUtf8File(ExpandConstant('{tmp}\known-files.txt'), Text) then begin
      Say('the known-files table could not be read: ' + Dir + ' left there');
      exit;
    end;
  end else
    ReadUtf8File(AddBackslash(Dir) + 'rebuild-files.sha256', Text);
  Lines := TStringList.Create;
  Done := TStringList.Create;
  try
    Lines.Text := Text;
    for I := 0 to Lines.Count - 1 do begin
      if (Length(Lines[I]) < 67) or (Lines[I][1] = '#') then continue;
      Sum := Copy(Lines[I], 1, 64);
      Rel := TrimText(Copy(Lines[I], 66, MaxInt));  // "<64 hex>  <path>"
      if (Rel <> '') and (Rel[1] = '*') then Rel := Copy(Rel, 2, MaxInt);
      if (Rel = '') or not SafeRel(Rel) then continue;
      if PlayersPart(Rel) then begin
        Say(Rel + ': in the player''s folders, never removed');
        continue;
      end;
      if Done.IndexOf(Lowercase(Rel)) >= 0 then continue;
      case RemoveIfOurs(Dir, Rel, Sum) of
        1: begin
             Gone := Gone + 1;
             Done.Add(Lowercase(Rel));
           end;
        2: begin
             Refused := Refused + 1;
             Done.Add(Lowercase(Rel));
           end;
      end;
    end;
    // What we shipped that is still there (changed since): said. The table lists a name once per sum, so a file is
    // kept only when none of its sums matched.
    for I := 0 to Lines.Count - 1 do begin
      if (Length(Lines[I]) < 67) or (Lines[I][1] = '#') then continue;
      Rel := TrimText(Copy(Lines[I], 66, MaxInt));
      if (Rel <> '') and (Rel[1] = '*') then Rel := Copy(Rel, 2, MaxInt);
      if (Rel = '') or not SafeRel(Rel) or PlayersPart(Rel) or (Done.IndexOf(Lowercase(Rel)) >= 0) then continue;
      if FileExists(AddBackslash(Dir) + Rel) then begin
        Done.Add(Lowercase(Rel));
        Stayed := Stayed + 1;
        if Stayed <= 5 then begin
          if Kept <> '' then Kept := Kept + ', ';
          Kept := Kept + Rel;
        end;
      end;
    end;
  finally
    Lines.Free;
    Done.Free;
  end;
  if Refused > 0 then begin
    // The record, unins000.* and the mark stay, so the game's start finds the folder and tries again.
    Note('The earlier MechWarrior 3 folder ' + Dir + ' can''t be cleared without an administrator; the game will try again at its next start.');
    exit;
  end;
  if not ByTable then DeleteFile(AddBackslash(Dir) + 'rebuild-files.sha256');
  DeleteFile(AddBackslash(Dir) + 'unins000.exe');
  DeleteFile(AddBackslash(Dir) + 'unins000.dat');
  DeleteFile(AddBackslash(Dir) + 'unins000.msg');
  // The mark goes only with the folder: one still holding anything keeps it (the game's start and TidyOldDefault find
  // the folder by it; bt dev 2, cases 6 and 9).
  if not HoldsAnything(Dir) or (OnlyMarkLeft(Dir) and MarkedForUs(Dir) and DeleteFile(AddBackslash(Dir) + Mark)) then RemoveDir(Dir);
  RepointPins(Dir + '\mw3.exe', ExpandConstant('{app}\mw3.exe'));
  if ByTable then Say(Dir + ': by name and sum, no record');
  if not DirExists(Dir) then Say('The earlier MechWarrior 3 folder ' + Dir + ' was removed (' + IntToStr(Gone) + ' files).')
  else if Stayed > 0 then begin
    if Stayed > 5 then Kept := Kept + ', and ' + IntToStr(Stayed - 5) + ' more';
    Note('The earlier MechWarrior 3 folder ' + Dir + ' was cleared; these files in it were changed since and stayed: ' + Kept + '.');
  end else
    Note('The earlier MechWarrior 3 folder ' + Dir + ' was cleared; what is left in it is yours and stayed.');
end;

// An earlier Setup's default folder, by OldParent (IsOldDefault's three places, or a twin's stand-ins).
function IsOldPlace(const Dir: String): Boolean;
var
  K: Integer;
  P: String;
begin
  Result := False;
  if CompareText(ExtractFileName(Dir), OldDefaultName) <> 0 then exit;
  for K := 0 to 2 do begin
    case K of 0: P := OldParent('pf64'); 1: P := OldParent('pf32'); else P := OldParent('userpf'); end;
    if (P <> '') and (CompareText(ExtractFileDir(Dir), P) = 0) then Result := True;
  end;
end;

// The folders an earlier Setup of ours used, both scopes: the old default and the family's.
procedure ClearOldInstalls();
var
  P: String;
  K: Integer;
begin
  for K := 0 to 2 do begin
    case K of 0: P := OldParent('pf64'); 1: P := OldParent('pf32'); else P := OldParent('userpf'); end;
    if P <> '' then ClearOldInstall(P + '\' + OldDefaultName, False);
  end;
  P := OldParent('pf64');
  if P <> '' then ClearOldInstall(P + '\BattleTech\' + GameName, False);
  P := OldParent('userpf');
  if P <> '' then ClearOldInstall(P + '\BattleTech\' + GameName, False);
end;

procedure WriteMark();
begin
  if MarkFolder(ExpandConstant('{app}')) then Say('the game folder marked: ' + ExpandConstant('{app}'))
  else Say('the game folder could not be marked: ' + ExpandConstant('{app}'));
end;

{ The folder above this game's is the family's from now on: the default for every game and the launcher. Not for a
  copy left in place in its old default (Program Files would become the family folder). }
procedure WriteRoot();
var
  Lines: TArrayOfString;
  Path, Tmp, Scope: String;
begin
  if IsOldDefault(RemoveBackslash(ExpandConstant('{app}'))) then begin
    Say('installed in place in the old default: the family folder not recorded');
    exit;
  end;
  Path := ExpandConstant(RootRecord);
  Tmp := Path + '.tmp';
  if IsAdminInstallMode then Scope := 'all' else Scope := 'user';
  SetArrayLength(Lines, 4);
  Lines[0] := 'root=' + ExtractFileDir(RemoveBackslash(ExpandConstant('{app}')));
  Lines[1] := 'scope=' + Scope;
  Lines[2] := 'by=mw3';
  Lines[3] := 'at=' + GetDateTimeString('yyyy/mm/dd', '-', ':');
  ForceDirectories(ExtractFileDir(Path));
  if SaveStringsToUTF8FileWithoutBOM(Tmp, Lines, False) and (not FileExists(Path) or DeleteFile(Path)) and RenameFile(Tmp, Path) then
    Say('the family folder recorded: ' + Lines[0] + ' (' + Scope + ')')
  else
    Say('the family folder could not be recorded in ' + Path);
end;

function HasProgram(const Dir: String): Boolean;
begin
  Result := FileExists(AddBackslash(Dir) + 'mw3.exe') or FileExists(AddBackslash(Dir) + 'mw3launcher.exe') or FileExists(AddBackslash(Dir) + 'mw3pm.exe');
end;

{ An earlier copy's folder in an old default (docs/upgrade-audit.md, gap 6), at every run: its empty folders removed,
  then its mark and the folder once nothing else is left. The game moves its own files out of it at its next start, but
  a user can't remove an all-users folder: this run can. Never the folder this run installed into, one still holding a
  program or an uninstaller, or one not marked for this game. }
procedure TidyOldDefault(const Dir: String);
var
  F: TFindRec;
  Kept: String;
begin
  if not DirExists(Dir) or not MarkedForUs(Dir) or (CompareText(Dir, RemoveBackslash(ExpandConstant('{app}'))) = 0) then exit;
  if FileExists(AddBackslash(Dir) + 'unins000.exe') or HasProgram(Dir) then exit;
  Kept := '';
  if FindFirst(AddBackslash(Dir) + '*', F) then
    try
      repeat
        if (F.Name = '.') or (F.Name = '..') or (CompareText(F.Name, Mark) = 0) then continue;
        if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0) and ((F.Attributes and $400) = 0) and RemoveDir(AddBackslash(Dir) + F.Name) then
          continue;
        if Kept = '' then Kept := F.Name;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  if Kept <> '' then begin
    Say(Dir + ', an earlier copy''s folder, still holds ' + Kept + ': left there (the game moves its own files out at its next start)');
    exit;
  end;
  if DeleteFile(AddBackslash(Dir) + Mark) and RemoveDir(Dir) then Say('an earlier copy''s empty folder removed: ' + Dir)
  else Say('an earlier copy''s empty folder could not be removed: ' + Dir);
end;

procedure TidyOldDefaults();
begin
  TidyOldDefault(ExpandConstant('{commonpf64}\') + OldDefaultName);
  TidyOldDefault(ExpandConstant('{commonpf32}\') + OldDefaultName);
  TidyOldDefault(ExpandConstant('{userpf}\') + OldDefaultName);
end;

// --- A Setup stopped part way (docs/windows.md); the same in every game's Setup but the folders and files named. ---
// Before the first file, so the next Setup knows a stopped first install's folder. It names the game, no version.
procedure MarkEarly();
var
  App: String;
begin
  App := ExpandConstant('{app}');
  if EarlyMark or (CompareText(RemoveBackslash(App), RemoveBackslash(FolderPassed)) <> 0) or FileExists(AddBackslash(App) + Mark) then exit;
  EarlyMark := True;
  MarkFolder(App);
end;

// A Setup that failed and took its files back: the mark goes too, and the folders only it kept.
procedure TakeEarlyMarkBack();
var
  App: String;
begin
  if not EarlyMark or Installed then exit;
  App := RemoveBackslashUnlessRoot(ExpandConstant('{app}'));
  if not OnlyMarkLeft(App) then exit;
  DeleteFile(AddBackslash(App) + Mark);
  if RemoveDir(App) and not EarlyRootHad then RemoveDir(ExtractFileDir(App));
end;

// Inno's name for a file it is writing: is-<5 to 10 letters and digits>.tmp.
function StoppedName(const Name: String): Boolean;
var
  I: Integer;
begin
  Result := False;
  if (Length(Name) < 12) or (Length(Name) > 17) or (Copy(Name, 1, 3) <> 'is-') or (Copy(Name, Length(Name) - 3, 4) <> '.tmp') then exit;
  for I := 4 to Length(Name) - 4 do
    if not (((Name[I] >= '0') and (Name[I] <= '9')) or ((Name[I] >= 'A') and (Name[I] <= 'Z'))) then exit;
  Result := True;
end;

procedure RemoveStoppedIn(const Dir: String; Deep: Boolean);
var
  F: TFindRec;
begin
  if not FindFirst(Dir + '\*', F) then exit;
  try
    repeat
      if F.Attributes and FILE_ATTRIBUTE_REPARSE_POINT <> 0 then continue;
      if F.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0 then begin
        if Deep and (F.Name <> '.') and (F.Name <> '..') then RemoveStoppedIn(Dir + '\' + F.Name, True);
      end else if StoppedName(F.Name) then begin
        if DeleteFile(Dir + '\' + F.Name) then Say('a stopped Setup''s file removed: ' + Dir + '\' + F.Name)
        else Say('a stopped Setup''s file could not be removed: ' + Dir + '\' + F.Name);
      end;
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

// The program's own folders, never install\ or another the player fills.
procedure RemoveStoppedFiles();
var
  App: String;
begin
  App := RemoveBackslash(ExpandConstant('{app}'));
  RemoveStoppedIn(App, False);
  RemoveStoppedIn(App + '\assets', True);
  RemoveStoppedIn(App + '\licenses', True);
end;

// A stopped first install's uninstaller has an empty list (Inno fills it last): it can't run, and Inno would put a
// second one beside it. Before an install only; a list there whose size can't be read is a good one.
procedure RemoveDeadUninstaller();
var
  Un: String;
  ListSize: Integer;
begin
  Un := RemoveBackslash(ExpandConstant('{app}')) + '\unins000';
  if not FileExists(Un + '.exe') then exit;
  if FileExists(Un + '.dat') and (not FileSize(Un + '.dat', ListSize) or (ListSize <> 0)) then exit;
  if not DeleteFile(Un + '.exe') then exit;
  DeleteFile(Un + '.dat');
  Say('a stopped Setup''s uninstaller without its list removed');
end;

#endif
#ifdef RemovesEarlier
// A line Want in Path, a small text file.
function HasLine(const Path, Want: String): Boolean;
var
  Lines: TArrayOfString;
  I: Integer;
begin
  Result := False;
  if not LoadStringsFromFile(Path, Lines) then exit;
  for I := 0 to GetArrayLength(Lines) - 1 do
    if CompareText(TrimText(Lines[I]), Want) = 0 then Result := True;
end;

// Another game's own copy in App: its Setup's (either scope), the launcher's (its record there), or one unpacked there
// that ran (that game's record of its program).
function OthersCopy(const App, KeyName, Key, UserFolder, Exe: String): Boolean;
begin
  Result := IsRegisteredAt(App, KeyName) or HasLine(App + '\rebuild-game.txt', 'game=' + Key) or
            HasLine(ExpandConstant('{userappdata}\BattleTech\') + UserFolder + '\rebuild-program.txt', 'program=' + App + '\' + Exe);
  if Result then Say(Exe + ' in ' + App + ' is another game''s own copy: left there');
end;

#endif
#ifdef Alone
// Files earlier versions shipped and this one doesn't, each by its exact name: once this version is all in, and by the
// uninstaller.
procedure RemoveEarlierNames();
var
  App: String;
begin
  App := RemoveBackslash(ExpandConstant('{app}'));
  DeleteFile(App + '\assets\launcher\plate.png');
  DeleteFile(App + '\licenses\SDL3-3.4.12\LICENSE.txt');
  RemoveDir(App + '\licenses\SDL3-3.4.12');
end;

// Those, and other games' in this folder, by this Setup only (known-files.txt isn't in the uninstaller). The
// combined package's Pirate's Moon and MechWarrior 1 Remake: only while no copy of that game is installed here, and only
// a file whose sum is one our Setups shipped (known-files.txt); any other is the player's or that game's and stays.
procedure RemoveEarlierFiles();
var
  App, Text, Rel: String;
  Lines: TStringList;
  Pm, Mw1: Boolean;
  I: Integer;
begin
  RemoveEarlierNames();
  App := RemoveBackslash(ExpandConstant('{app}'));
  Pm := FileExists(App + '\mw3pm.exe') and not OthersCopy(App, '{#PmKeyName}', 'pm', 'Pirate''s Moon', 'mw3pm.exe');
  Mw1 := (FileExists(App + '\mw1.exe') or DirExists(App + '\mw1data')) and
         not OthersCopy(App, '{#Mw1KeyName}', 'mw1', 'MechWarrior 1 Remake', 'mw1.exe');
  if not Pm and not Mw1 then exit;
  ExtractTemporaryFile('known-files.txt');
  if not ReadUtf8File(ExpandConstant('{tmp}\known-files.txt'), Text) then exit;
  Lines := TStringList.Create;
  try
    Lines.Text := Text;
    for I := 0 to Lines.Count - 1 do begin
      if (Length(Lines[I]) < 67) or (Lines[I][1] = '#') then continue;
      Rel := TrimText(Copy(Lines[I], 66, MaxInt));
      if not SafeRel(Rel) then continue;
      if (Pm and (CompareText(Rel, 'mw3pm.exe') = 0)) or
         (Mw1 and ((CompareText(Rel, 'mw1.exe') = 0) or (CompareText(Copy(Rel, 1, 8), 'mw1data\') = 0) or
                   (CompareText(Rel, 'README-MW1.txt') = 0) or (CompareText(Rel, 'THIRD-PARTY-MW1.txt') = 0))) then
        if RemoveIfOurs(App, Rel, Copy(Lines[I], 1, 64)) = 1 then Say('an earlier version''s file removed: ' + Rel);
    end;
  finally
    Lines.Free;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then begin
    EarlyRootHad := DirExists(ExtractFileDir(RemoveBackslashUnlessRoot(ExpandConstant('{app}'))));
    RemoveStoppedFiles();
    RemoveDeadUninstaller();
  end;
  if CurStep <> ssPostInstall then exit;
  Installed := True;
  if not FileExists(ExpandConstant('{app}\mw3.exe')) then begin
    Say('this install has no mw3.exe in ' + ExpandConstant('{app}') + ': nothing more done');
    exit;
  end;
  RemoveEarlierFiles();
  WriteMark();
  WriteRoot();
  if (OldDir <> '') and not OldInPlace then MoveFromOld();
  if (OwnPrev <> '') and IsOldPlace(OwnPrev) then ClearOldInstall(OwnPrev, True);
  ClearOldInstalls();
  TidyOldDefaults();
end;

procedure DeinitializeSetup();
begin
  TakeEarlyMarkBack();
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (Notes <> '') then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + Notes;
end;

// Folders of the package's left empty: Inno removes only those its last Setup made. One holding a player's file stays.
procedure RemoveEmptyIn(const Dir: String);
var
  F: TFindRec;
begin
  if IsLinkOrJunction(Dir) then exit;
  if FindFirst(Dir + '\*', F) then
    try
      repeat
        if (F.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0) and (F.Name <> '.') and (F.Name <> '..') then RemoveEmptyIn(Dir + '\' + F.Name);
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  RemoveDir(Dir);
end;

// What the uninstaller's list may lack (UninstallLogMode): the folders, and a desktop shortcut to this copy an earlier
// Setup made and the last one was told not to. install\, video\ and music\ are the player's: only when empty,
// and never a link.
procedure RemoveOurLeftovers();
var
  App, Link: String;
  Shell: Variant;
begin
  App := RemoveBackslash(ExpandConstant('{app}'));
  RemoveEmptyIn(App + '\assets');
  RemoveEmptyIn(App + '\licenses');
  if not IsLinkOrJunction(App + '\install') then RemoveDir(App + '\install');
  if not IsLinkOrJunction(App + '\video') then RemoveDir(App + '\video');
  if not IsLinkOrJunction(App + '\music') then RemoveDir(App + '\music');
  Link := ExpandConstant('{autodesktop}') + '\{#Shortcut}.lnk';
  if not FileExists(Link) then exit;
  try
    Shell := CreateOleObject('WScript.Shell');
    if CompareText(Shell.CreateShortcut(Link).TargetPath, App + '\{#Program}') = 0 then DeleteFile(Link);
  except
    Say(Link + ' could not be read: ' + GetExceptionMessage);
  end;
end;

// The mark goes with the folder. With a player's file left in it (the game files in install\) the mark stays: the
// folder is still this game's.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  App: String;
begin
  if CurUninstallStep = usUninstall then begin
    RemoveStoppedFiles();
    RemoveEarlierNames();
  end;
  if CurUninstallStep <> usPostUninstall then exit;
  RemoveOurLeftovers();
  App := RemoveBackslash(ExpandConstant('{app}'));
  if not DirExists(App) then exit;
  DeleteFile(App + '\' + Mark);
  if not RemoveDir(App) then MarkFolder(App);
end;
#endif

#ifdef LauncherOnly
// The games an earlier package carried (1.2.4 and before, or MechWarrior 3 alone under this AppId), once this version is
// all in: the launcher would start an old one beside it (docs/launcher.md, Games on demand). As MechWarrior 3 alone's: a
// game with a copy of its own here stays, and only a file whose sum is one our Setups shipped goes.
procedure RemoveEarlierFiles();
var
  App, Text, Rel: String;
  Lines: TStringList;
  Mw3, Pm, Mw1: Boolean;
  I: Integer;
begin
  // MechWarrior 3's shortcuts, from before the combined package became BattleTech; now its own Setup's.
  if not RegKeyExists(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AloneKeyName}') and
     not RegKeyExists(HKLM, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#AloneKeyName}') then begin
    DeleteFile(ExpandConstant('{autoprograms}\MechWarrior 3.lnk'));
    DeleteFile(ExpandConstant('{autodesktop}\MechWarrior 3.lnk'));
  end;
  App := RemoveBackslash(ExpandConstant('{app}'));
  Mw3 := not OthersCopy(App, '{#AloneKeyName}', 'mw3', 'MechWarrior 3', 'mw3.exe');
  Pm := not OthersCopy(App, '{#PmKeyName}', 'pm', 'Pirate''s Moon', 'mw3pm.exe');
  Mw1 := not OthersCopy(App, '{#Mw1KeyName}', 'mw1', 'MechWarrior 1 Remake', 'mw1.exe');
  ExtractTemporaryFile('known-files.txt');
  if not ReadUtf8File(ExpandConstant('{tmp}\known-files.txt'), Text) then exit;
  Lines := TStringList.Create;
  try
    Lines.Text := Text;
    for I := 0 to Lines.Count - 1 do begin
      if (Length(Lines[I]) < 67) or (Lines[I][1] = '#') then continue;
      Rel := TrimText(Copy(Lines[I], 66, MaxInt));
      if not SafeRel(Rel) then continue;
      if (Mw3 and ((CompareText(Rel, 'mw3.exe') = 0) or (CompareText(Rel, 'mw3import.exe') = 0) or (CompareText(Rel, 'mw3indeo.exe') = 0) or
                   ((Pos('\', Rel) = 0) and (CompareText(ExtractFileExt(Rel), '.dll') = 0) and
                    ((CompareText(Copy(Rel, 1, 2), 'av') = 0) or (CompareText(Copy(Rel, 1, 2), 'sw') = 0))))) or
         (Pm and (CompareText(Rel, 'mw3pm.exe') = 0)) or
         (Mw1 and ((CompareText(Rel, 'mw1.exe') = 0) or (CompareText(Copy(Rel, 1, 8), 'mw1data\') = 0) or
                   (CompareText(Rel, 'README-MW1.txt') = 0) or (CompareText(Rel, 'THIRD-PARTY-MW1.txt') = 0))) then
        if RemoveIfOurs(App, Rel, Copy(Lines[I], 1, 64)) = 1 then Say('an earlier version''s file removed: ' + Rel);
    end;
  finally
    Lines.Free;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then RemoveEarlierFiles();
end;
#endif
