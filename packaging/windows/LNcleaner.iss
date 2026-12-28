; LNcleaner - AGPL-3.0-only
; ISCC /DVersion=0.5.0 /DArtefacts=<dossier LNcleaner_artefacts\Release> packaging\windows\LNcleaner.iss
#ifndef Version
  #error Version manquante
#endif
#ifndef Artefacts
  #error Artefacts manquant
#endif

[Setup]
; Ne jamais changer cet identifiant : il relie les mises a jour et la desinstallation.
AppId={{BC0F84D7-BEC0-477A-ABC6-C40F7DBBF526}
AppName=LNcleaner
AppVersion={#Version}
AppPublisher=Lnkhey
DefaultDirName={autopf}\LNcleaner
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=yes
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Le DAW n'est jamais ferme d'office : on demande de le faire (voir [Code]).
CloseApplications=no
WizardStyle=modern dark
SetupIconFile=LNcleaner.ico
UninstallDisplayIcon={app}\LNcleaner.ico
OutputBaseFilename=LNcleaner-{#Version}-Windows
Compression=lzma2/max
SolidCompression=yes

[Types]
Name: "full"; Description: "Everything"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (most DAWs)"; Types: full custom
Name: "clap"; Description: "CLAP plugin (Bitwig Studio, REAPER)"; Types: full custom
Name: "app"; Description: "Standalone app (no DAW needed)"; Types: full custom

; Une version copiee a la main a deja cree ces dossiers : sans cela, la desinstallation les laisserait vides.
[Dirs]
Name: "{autocf64}\VST3\LNcleaner.vst3"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{autocf64}\VST3\LNcleaner.vst3\Contents"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{autocf64}\VST3\LNcleaner.vst3\Contents\Resources"; Components: vst3; Flags: uninsalwaysuninstall
Name: "{autocf64}\VST3\LNcleaner.vst3\Contents\x86_64-win"; Components: vst3; Flags: uninsalwaysuninstall

[Files]
Source: "{#Artefacts}\VST3\LNcleaner.vst3\*"; DestDir: "{autocf64}\VST3\LNcleaner.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Artefacts}\CLAP\LNcleaner.clap"; DestDir: "{autocf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Artefacts}\Standalone\LNcleaner.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "LNcleaner.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\..\THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\LNcleaner"; Filename: "{app}\LNcleaner.exe"; Components: app

[Code]
function InUse(const Path: String): Boolean;
var
  Stream: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then Exit;
  try
    Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareExclusive);
    Stream.Free;
  except
    Result := True;
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID <> wpReady then Exit;
  if InUse(ExpandConstant('{autocf64}\VST3\LNcleaner.vst3\Contents\x86_64-win\LNcleaner.vst3'))
     or InUse(ExpandConstant('{autocf64}\CLAP\LNcleaner.clap')) or InUse(ExpandConstant('{app}\LNcleaner.exe')) then
  begin
    SuppressibleMsgBox('LNcleaner is open. Save your work, close your DAW, then click Install again.', mbInformation, MB_OK, IDOK);
    Result := False;
  end;
end;
