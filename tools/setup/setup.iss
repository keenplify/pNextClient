; Online installer for Counter-Strike 1.6 with the pNextClient fork.
; It carries only NextClientPlay.exe, which downloads the game files and the latest release into
; the chosen folder, and later keeps that folder up to date each time the game is started.

#define AppName "Counter-Strike 1.6 pNextClient"
#define Program "NextClientPlay.exe"

[Setup]
AppId={{6B0E3B4E-6E0C-4C3B-9B56-7C1F4C2D9A11}
AppName={#AppName}
AppVersion=1.1.0
AppPublisher=keenplify
AppPublisherURL=https://github.com/keenplify/pNextClient
DefaultDirName={sd}\Games\{#AppName}
DisableDirPage=no
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ExtraDiskSpaceRequired=1300000000
OutputDir=output
OutputBaseFilename=CounterStrike-pNextClient-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\cstrike.exe

[Messages]
SelectDirLabel3=Setup downloads Counter-Strike 1.6 and the latest pNextClient into the following folder. About 1.2 GB of free space is needed. Do not choose a folder inside a Steam library.
FinishedLabel=Setup has finished. Steam is not required to play: without it the bundled emulator starts the game, with it you keep your real identity and VAC-secured servers work. The shortcut checks for a new pNextClient release each time and updates before the game starts.

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"
; Offered only when 1.6 Competitive is not on this computer yet, so it is never installed twice.
Name: competitive; Description: "Install 1.6 Competitive (matchmaking, ranks and skins for this game)"; Check: not CompetitiveInstalled

[Files]
Source: "target\i686-pc-windows-msvc\release\{#Program}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\Counter Strike"; Filename: "{app}\{#Program}"; WorkingDir: "{app}"; IconFilename: "{app}\cstrike.exe"; Tasks: desktopicon
Name: "{autoprograms}\Counter Strike"; Filename: "{app}\{#Program}"; WorkingDir: "{app}"; IconFilename: "{app}\cstrike.exe"

[Run]
Filename: "{app}\{#Program}"; Description: "Start Counter-Strike"; Flags: postinstall nowait skipifsilent unchecked

[UninstallRun]
; Removes the files the program downloaded. Player files (settings, maps, demos) stay.
Filename: "{app}\{#Program}"; Parameters: "--uninstall"; Flags: runhidden; RunOnceId: "GameFiles"

[Code]
const
  // Redirects to the newest 1.6 Competitive Windows installer.
  CompetitiveUrl = 'https://www.papamo.dev/16competitive/download/windows';
  CompetitiveSetup = '16competitive-setup.exe';

var
  DownloadPage: TOutputProgressWizardPage;
  DownloadError: String;
  CompetitiveReady: Boolean;

function CompetitiveListed(const Root: Integer): Boolean;
var
  Names: TArrayOfString;
  Name: String;
  Index: Integer;
begin
  Result := False;
  if RegGetSubkeyNames(Root, 'Software\Microsoft\Windows\CurrentVersion\Uninstall', Names) then
    for Index := 0 to GetArrayLength(Names) - 1 do
      if RegQueryStringValue(Root, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + Names[Index], 'DisplayName', Name)
        and (Name = '1.6 Competitive') then
      begin
        Result := True;
        exit;
      end;
end;

// True when 1.6 Competitive is installed for this user or for the whole computer.
function CompetitiveInstalled: Boolean;
begin
  Result := CompetitiveListed(HKCU) or CompetitiveListed(HKLM32) or
    (IsWin64 and CompetitiveListed(HKLM64)) or
    FileExists(ExpandConstant('{localappdata}\Programs\16competitive-client\16competitive-client.exe'));
end;

function FolderIsEmpty(const Folder: String): Boolean;
var
  Found: TFindRec;
begin
  Result := True;
  if FindFirst(AddBackslash(Folder) + '*', Found) then
  try
    repeat
      if (Found.Name <> '.') and (Found.Name <> '..') then
        Result := False;
    until not Result or not FindNext(Found);
  finally
    FindClose(Found);
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Folder: String;
begin
  Result := True;
  if CurPageID <> wpSelectDir then
    exit;
  Folder := RemoveBackslashUnlessRoot(WizardDirValue);
  if Pos('\steamapps\', Lowercase(Folder) + '\') > 0 then
  begin
    MsgBox('Choose a folder outside your Steam library. pNextClient must not be installed into Steam''s own game folder.', mbError, MB_OK);
    Result := False;
  end
  else if DirExists(Folder) and not FolderIsEmpty(Folder) and
    not FileExists(Folder + '\{#Program}') and not FileExists(Folder + '\nextclient-setup.json') then
  begin
    MsgBox('This folder already contains other files. Choose an empty or new folder.', mbError, MB_OK);
    Result := False;
  end;
end;

procedure DownloadLog(const Line: String; const Error, FirstLine: Boolean);
var
  Rest: String;
  Split: Integer;
begin
  if Copy(Line, 1, 2) = 'E' + #9 then
    DownloadError := Copy(Line, 3, Length(Line))
  else if Copy(Line, 1, 2) = 'P' + #9 then
  begin
    Rest := Copy(Line, 3, Length(Line));
    Split := Pos(#9, Rest);
    if Split > 0 then
    begin
      DownloadPage.SetProgress(StrToIntDef(Copy(Rest, 1, Split - 1), 0), 100);
      DownloadPage.SetText(Copy(Rest, Split + 1, Length(Rest)), '');
    end;
  end;
end;

// 1.6 Competitive is optional: when its download fails, setup goes on without it.
procedure DownloadCompetitive;
var
  Page: TDownloadWizardPage;
begin
  CompetitiveReady := False;
  if CompetitiveInstalled then
    exit;
  Page := CreateDownloadPage('Downloading', 'Setup is downloading 1.6 Competitive.', nil);
  Page.Add(CompetitiveUrl, CompetitiveSetup, '');
  Page.Show;
  try
    try
      Page.Download;
      CompetitiveReady := True;
    except
      SuppressibleMsgBox('1.6 Competitive could not be downloaded, so setup continues without it. You can get it later from papamo.dev/16competitive.', mbInformation, MB_OK, IDOK);
    end;
  finally
    Page.Hide;
  end;
end;

// Runs before any file is installed, so a failed download leaves nothing registered.
// A second attempt continues with what is already in the folder.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
begin
  Result := '';
  DownloadError := '';
  ExtractTemporaryFile('{#Program}');
  DownloadPage := CreateOutputProgressPage('Downloading', 'Setup is downloading Counter-Strike and pNextClient. This can take several minutes.');
  DownloadPage.Show;
  try
    if not ExecAndLogOutput(ExpandConstant('{tmp}\{#Program}'),
      '--install --dir "' + RemoveBackslashUnlessRoot(WizardDirValue) + '"', '', SW_HIDE,
      ewWaitUntilTerminated, Code, @DownloadLog) then
      Result := 'Setup could not start the download.'
    else if Code <> 0 then
    begin
      if DownloadError = '' then
        DownloadError := 'The download did not finish.';
      Result := DownloadError + #13#10#13#10 + 'Check your internet connection and run setup again; it continues where it stopped.';
    end;
  finally
    DownloadPage.Hide;
  end;
  if (Result = '') and WizardIsTaskSelected('competitive') then
    DownloadCompetitive;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Code: Integer;
begin
  if (CurStep <> ssPostInstall) or not CompetitiveReady then
    exit;
  WizardForm.StatusLabel.Caption := 'Installing 1.6 Competitive...';
  // Its own installer runs silently and adds its own shortcuts and uninstaller.
  if not Exec(ExpandConstant('{tmp}\' + CompetitiveSetup), '/S', '', SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
    SuppressibleMsgBox('1.6 Competitive could not be installed. Counter-Strike is installed; you can get 1.6 Competitive later from papamo.dev/16competitive.', mbInformation, MB_OK, IDOK);
end;
