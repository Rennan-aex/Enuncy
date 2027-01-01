; Instala, atualiza e remove o Enuncy. Montado por montar.cmake, que gera a lista de arquivos. Nunca acessa a rede.
; Os dados da pessoa ficam em %LOCALAPPDATA%\Enuncy. Nada daqui os lê, muda ou apaga: só o programa apaga, na conta dela e a pedido.
; Com TESTING, o mesmo instalador roda sem administrador, em pastas próprias, e pode parar em um ponto escolhido.

#ifdef TESTING
  #define After(str Point) "; AfterInstall: StopAt('" + Point + "')"
#else
  #define After(str Point) ""
#endif

[Setup]
#ifdef TESTING
AppId=Enuncy.Teste.{param:CASE|0}
AppName=Enuncy Teste
DefaultDirName={param:DIR}
PrivilegesRequired=lowest
UsePreviousLanguage=no
#else
AppId={{6D0A5B0E-6B0C-4B0F-9B58-2E1D7C7A41F3}
AppName=Enuncy
DefaultDirName={autopf}\Enuncy
PrivilegesRequired=admin
#endif
AppVersion={#Version}
AppVerName=Enuncy {#Version}
AppPublisher=Rennan
VersionInfoVersion={#Version}
VersionInfoDescription=Instalador do Enuncy
UninstallDisplayName=Enuncy
UninstallDisplayIcon={app}\enuncy.exe
SetupIconFile={#SourcePath}..\..\src\enuncy.ico
SetupArchitecture=x64
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
DisableDirPage=yes
DisableProgramGroupPage=yes
; A pessoa vê a licença do Enuncy e os avisos das partes de terceiros, como pedem os termos da Microsoft.
LicenseFile={#Package}\LICENSE.txt
InfoBeforeFile={#Package}\AVISOS.txt
; O Windows fecharia o programa sem perguntar do texto. Quem pede é LeaveProgram, abaixo.
CloseApplications=no
RestartApplications=no
RestartIfNeededByRun=no
TimeStampsInUTC=yes
WizardStyle=modern dynamic
Compression=lzma2
SolidCompression=no

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Messages]
WizardInfoBefore=Avisos de terceiros
InfoBeforeLabel=Estes são os termos das partes que não são do Enuncy.
InfoBeforeClickLabel=
ReadyLabel1=Falta só instalar.
ReadyLabel2a=Clique em Instalar para continuar, ou em Voltar para rever os termos.
ReadyLabel2b=Clique em Instalar para continuar, ou em Voltar para rever os termos.
FinishedHeadingLabel=O Enuncy foi instalado
FinishedLabelNoIcons=O Enuncy está pronto neste computador.
FinishedLabel=Ele está no menu Iniciar. Para remover, use a lista de aplicativos do Windows.
ConfirmUninstall=Remover o %1 deste computador?%n%nNa próxima janela, você escolhe o que fazer com os seus dados.
UninstalledAll=O %1 foi removido.

[Icons]
#ifdef TESTING
Name: "{param:MENU}\Enuncy"; Filename: "{app}\enuncy.exe"
#else
Name: "{autoprograms}\Enuncy"; Filename: "{app}\enuncy.exe"
#endif

[Run]
; Na conta da pessoa, e nunca como administrador.
Filename: "{app}\enuncy.exe"; Description: "Abrir o Enuncy"; Flags: postinstall nowait skipifsilent runasoriginaluser; Check: Whole

[Code]
const
  LeaveFree = 0;
  LeaveStaying = 1;
  LeaveLeaving = 2;
  LeaveSilent = 3;

type
  TEngineFile = record
    Engine, Name, Hash: String;
    Size: Int64;
    Copying: Boolean;
  end;
  TOwnFile = record
    Name, Hash: String;
  end;

var
  Engines: array of TEngineFile;
  Own: array of TOwnFile;
  { O que ficou faltando no fim. Vazio, a instalação está inteira. }
  Missing: String;
  EraseData: Boolean;

function FindWindowEx(Parent, After: HWND; ClassName: String; Title: UINT_PTR): HWND;
  external 'FindWindowExW@user32.dll stdcall';
function GetWindowThreadProcessId(Window: HWND; var Process: DWORD): DWORD;
  external 'GetWindowThreadProcessId@user32.dll stdcall';
function OpenProcess(Access: DWORD; Inherit: BOOL; Process: DWORD): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function QueryFullProcessImageName(Process: THandle; Flags: DWORD; Path: String; var Size: DWORD): BOOL;
  external 'QueryFullProcessImageNameW@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): BOOL;
  external 'CloseHandle@kernel32.dll stdcall';
function SendMessageTimeout(Window: HWND; Message: UINT; W: WPARAM; L: LPARAM; Flags, Limit: UINT; var Answer: DWORD_PTR): LRESULT;
  external 'SendMessageTimeoutW@user32.dll stdcall';
function CreateFile(Path: String; Access, Share: DWORD; Security: UINT_PTR; Creation, Flags: DWORD; Template: THandle): THandle;
  external 'CreateFileW@kernel32.dll stdcall';
#ifdef TESTING
function GetCurrentProcess: THandle;
  external 'GetCurrentProcess@kernel32.dll stdcall';
function TerminateProcess(Process: THandle; Code: UINT): BOOL;
  external 'TerminateProcess@kernel32.dll stdcall';

{ Cai aqui, como em uma queda de energia: nada é desfeito nem anotado. }
procedure StopAt(const Point: String);
begin
  if CompareText(ExpandConstant('{param:STOP}'), Point) = 0 then
    TerminateProcess(GetCurrentProcess, 77);
end;

procedure FillDisk(const Left: Integer);
var
  Free, Total: Int64;
  Part, Path: String;
begin
  Path := AddBackslash(ExtractFileDrive(ExpandConstant('{app}'))) + 'cheio.bin';
  { De megabyte em megabyte, e o fim em pedaços pequenos. }
  Part := StringOfChar('x', 1024 * 1024);
  while GetSpaceOnDisk64(ExtractFileDrive(Path) + '\', Free, Total) and (Free > (Left + 2048) * 1024) and SaveStringToFile(Path, Part, True) do;
  Part := StringOfChar('x', 4096);
  while GetSpaceOnDisk64(ExtractFileDrive(Path) + '\', Free, Total) and (Free > Left * 1024) and SaveStringToFile(Path, Part, True) do;
end;
#endif

procedure AddEngine(const Engine, Name: String; const Size: Int64; const Hash: String);
var
  At: Integer;
begin
  At := GetArrayLength(Engines);
  SetArrayLength(Engines, At + 1);
  Engines[At].Engine := Engine;
  Engines[At].Name := Name;
  Engines[At].Size := Size;
  Engines[At].Hash := Hash;
end;

procedure AddOwn(const Name, Hash: String);
var
  At: Integer;
begin
  At := GetArrayLength(Own);
  SetArrayLength(Own, At + 1);
  Own[At].Name := Name;
  Own[At].Hash := Hash;
end;

procedure FillLists; forward;

{ ---------- o que está ao lado do instalador ---------- }

function Beside(const Engine: String): String;
begin
  Result := ExpandConstant('{src}\motores\') + Engine;
end;

function InstalledEngine(const At: Integer): String;
begin
  Result := ExpandConstant('{app}\motores\') + Engines[At].Engine + '\' + Engines[At].Name;
end;

{ O instalador leva este motor agora. }
function Bringing(const Engine: String): Boolean;
begin
  Result := DirExists(Beside(Engine));
end;

{ O motor fica na instalação, porque veio agora ou porque já estava lá. }
function Having(Engine: String): Boolean;
begin
  Result := Bringing(Engine) or DirExists(ExpandConstant('{app}\motores\') + Engine);
end;

function Copying(At: Integer): Boolean;
begin
  Result := Engines[At].Copying;
end;

{ Antes de mexer em qualquer coisa. Uma pasta pela metade é recusada com o nome do arquivo. O conteúdo é conferido ao copiar. }
function BesideFault: String;
var
  At: Integer;
  Size: Int64;
  Path: String;
begin
  Result := '';
  for At := 0 to GetArrayLength(Engines) - 1 do
    if Bringing(Engines[At].Engine) then begin
      Path := Beside(Engines[At].Engine) + '\' + Engines[At].Name;
      if not FileSize64(Path, Size) then
        Result := 'Falta um arquivo na pasta motores, ao lado do instalador:'
      else if Size <> Engines[At].Size then
        Result := 'Este arquivo da pasta motores não é o esperado:';
      if Result <> '' then begin
        Result := Result + #13#10 + Path + #13#10#13#10 +
          'Monte a pasta de novo e abra o instalador outra vez. Para instalar só o programa, tire a pasta motores de lá. Nada foi mudado.';
        Exit;
      end;
    end;
end;

{ Lê os que já estão instalados. Os certos não são copiados de novo. }
procedure CompareEngines;
var
  At, Total: Integer;
  Size: Int64;
  Path: String;
  Page: TOutputProgressWizardPage;
begin
  Total := GetArrayLength(Engines);
  Page := CreateOutputProgressPage('Conferindo os motores', 'O que já está certo neste computador não é copiado de novo.');
  Page.Show;
  try
    for At := 0 to Total - 1 do begin
      Engines[At].Copying := Bringing(Engines[At].Engine);
      if not Engines[At].Copying then Continue;
      Path := InstalledEngine(At);
      Page.SetText('Lendo:', Path);
      Page.SetProgress(At, Total);
      if FileSize64(Path, Size) and (Size = Engines[At].Size) then
        try
          Engines[At].Copying := CompareText(GetSHA256OfFile(Path), Engines[At].Hash) <> 0;
        except
          { Não deu para ler. Vai de novo. }
        end;
    end;
  finally
    Page.Hide;
  end;
end;

{ O arquivo antigo só sai depois que o novo está inteiro, então o maior deles precisa caber duas vezes. }
function SpaceFault: String;
var
  At: Integer;
  Needed, Free, Total: Int64;
  Drive: String;
begin
  Result := '';
#ifdef TESTING
  Needed := 16 * 1024 * 1024;
#else
  { O programa, o desinstalador e uma folga. }
  Needed := 32 * 1024 * 1024;
#endif
  for At := 0 to GetArrayLength(Engines) - 1 do
    if Engines[At].Copying then Needed := Needed + Engines[At].Size;
  Drive := AddBackslash(ExtractFileDrive(ExpandConstant('{app}')));
  if GetSpaceOnDisk64(Drive, Free, Total) and (Free < Needed) then
    Result := 'Falta espaço no disco ' + Drive + ' para instalar. São precisos ' + IntToStr(Needed div (1024 * 1024)) +
      ' MB, e há ' + IntToStr(Free div (1024 * 1024)) + ' MB livres. Nada foi mudado.';
end;

{ ---------- versão ---------- }

function NewerFault(const Folder: String): String;
var
  Present, Ours: Int64;
  Text: String;
begin
  Result := '';
  if GetPackedVersion(AddBackslash(Folder) + 'enuncy.exe', Present) and StrToVersion('{#Version}', Ours) and
     (ComparePackedVersion(Present, Ours) > 0) then begin
    GetVersionNumbersString(AddBackslash(Folder) + 'enuncy.exe', Text);
    { O Windows diz 1.1.0.0, e o Enuncy, 1.1.0. }
    Text := Copy(Text, 1, Length(Text) - 2);
    Result := 'Já há uma versão mais nova do Enuncy instalada, a ' + Text + '. Esta é a {#Version}. Nada foi mudado.';
  end;
end;

{ ---------- programa aberto ---------- }

{ Pergunta ao Enuncy desta instalação se ele pode fechar. Outra cópia, em outra pasta, não é incomodada. }
function AskProgram(const Go: Boolean): Integer;
var
  Window: HWND;
  Id, Size: DWORD;
  Process: THandle;
  Path: String;
  Answer: DWORD_PTR;
  W: WPARAM;
begin
  Result := LeaveFree;
  Window := FindWindowEx(0, 0, 'Enuncy.Host', 0);
  while Window <> 0 do begin
    Id := 0;
    GetWindowThreadProcessId(Window, Id);
    Process := OpenProcess($1000, False, Id);
    if Process <> 0 then begin
      Size := 4096;
      Path := StringOfChar(' ', Size);
      if QueryFullProcessImageName(Process, 0, Path, Size) then Path := Copy(Path, 1, Size) else Path := '';
      CloseHandle(Process);
      if CompareText(Path, ExpandConstant('{app}\enuncy.exe')) = 0 then begin
        Answer := 0;
        if Go then W := 1 else W := 0;
        if (SendMessageTimeout(Window, RegisterWindowMessage('Enuncy.Leave'), W, 0, 2, 5000, Answer) = 0) or
           ((Answer <> LeaveStaying) and (Answer <> LeaveLeaving)) then
          Answer := LeaveSilent;
        Result := Answer;
        Exit;
      end;
    end;
    Window := FindWindowEx(0, Window, 'Enuncy.Host', 0);
  end;
end;

function Locked(const Path: String): Boolean;
var
  Handle: THandle;
begin
  Result := False;
  if not FileExists(Path) then Exit;
  Handle := CreateFile(Path, $C0000000, 0, 0, 3, 0, 0);
  Result := Handle = THandle(-1);
  if not Result then CloseHandle(Handle);
end;

{ O primeiro arquivo da instalação que alguém ainda usa. Vale também para outra conta do Windows aberta ao mesmo tempo. }
function FirstLocked: String;
var
  At: Integer;
begin
  for At := 0 to GetArrayLength(Own) - 1 do begin
    Result := ExpandConstant('{app}\') + Own[At].Name;
    if Locked(Result) then Exit;
  end;
  for At := 0 to GetArrayLength(Engines) - 1 do begin
    Result := InstalledEngine(At);
    if Locked(Result) then Exit;
  end;
  Result := '';
end;

{ Só volta com o programa fechado e os arquivos livres. Vazio, pode seguir. Nunca fecha com um texto aberto, e nunca à força. }
function LeaveProgram(const Doing: String): String;
var
  Answer, Tries: Integer;
  Title, Text, Path: String;
  Labels: TArrayOfString;
begin
  SetArrayLength(Labels, 2);
  Labels[0] := 'Tentar de novo';
  Labels[1] := 'Cancelar';
  repeat
    Answer := AskProgram(True);
    Path := '';
    if Answer = LeaveStaying then begin
      Title := 'O Enuncy está em uso';
      Text := 'Há um texto ou uma página aberta nele. Termine por lá e tente de novo. Nada é fechado sem você.';
    end else if Answer = LeaveSilent then begin
      Title := 'O Enuncy está aberto e não respondeu';
      Text := 'Feche o Enuncy pelo ícone dele, ao lado do relógio, e tente de novo.';
    end else begin
      { Ao fechar, ele ainda guarda as preferências e encerra os motores. }
      for Tries := 1 to 100 do begin
        Path := FirstLocked;
        if Path = '' then Break;
        if (Answer = LeaveFree) and (Tries > 20) then Break;
        Sleep(200);
      end;
      if Path = '' then begin
        Result := '';
        Exit;
      end;
      Title := 'Um arquivo do Enuncy está em uso';
      Text := Path + #13#10#13#10 + 'O Enuncy pode estar aberto em outra conta deste computador. Feche o programa que usa o arquivo e tente de novo.';
    end;
  until SuppressibleTaskDialogMsgBox(Title, Text, mbError, MB_RETRYCANCEL, Labels, 0, IDCANCEL) <> IDRETRY;
  Result := Title + '. ' + Doing;
end;

{ ---------- instalar ---------- }

{ Uma primeira instalação que caiu deixa o desinstalador sem registro nenhum. Sem isto, a próxima criaria outro ao lado, e ele ficaria para sempre. }
procedure DropLostUninstaller;
var
  Key, Command: String;
begin
#ifdef TESTING
  Key := ExpandConstant('Enuncy.Teste.{param:CASE|0}_is1');
#else
  Key := '{6D0A5B0E-6B0C-4B0F-9B58-2E1D7C7A41F3}_is1';
#endif
  if RegQueryStringValue(HKA, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + Key, 'UninstallString', Command) and
     (CompareText(RemoveQuotes(Command), ExpandConstant('{app}\unins000.exe')) = 0) then Exit;
  DeleteFile(ExpandConstant('{app}\unins000.exe'));
  DeleteFile(ExpandConstant('{app}\unins000.dat'));
end;

function InitializeSetup: Boolean;
var
  Fault: String;
begin
  FillLists;
  Result := True;
#ifndef TESTING
  { Antes da licença. A pasta de verdade é conferida de novo na hora de copiar. }
  Fault := NewerFault(ExpandConstant('{autopf}\Enuncy'));
  if Fault = '' then Fault := BesideFault;
  if Fault <> '' then begin
    SuppressibleMsgBox(Fault, mbCriticalError, MB_OK, IDOK);
    Result := False;
  end;
#endif
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Missing := '';
  Result := NewerFault(ExpandConstant('{app}'));
  if Result = '' then Result := BesideFault;
  if Result = '' then begin
    CompareEngines;
    Result := SpaceFault;
  end;
  { Por último, para o programa só fechar quando o resto já pode acontecer. }
  if Result = '' then Result := LeaveProgram('Nada foi mudado.');
  if Result = '' then DropLostUninstaller;
#ifdef TESTING
  if Result = '' then StopAt('antes');
  { Outro programa enche o disco depois da conferência, até sobrar só isto, em KB. }
  if (Result = '') and (ExpandConstant('{param:FILL}') <> '') then FillDisk(StrToInt(ExpandConstant('{param:FILL}')));
  { Outro programa pega este arquivo depois da conferência e só solta quando o instalador sai. }
  if (Result = '') and (ExpandConstant('{param:GRAB}') <> '') then
    CreateFile(ExpandConstant('{app}\{param:GRAB}'), $80000000, 0, 0, 3, 0, 0);
#endif
end;

function EngineLine(const Engine, Title, Space, NewLine: String): String;
begin
  Result := Space + Title;
  if Bringing(Engine) then Result := Result + ': vem junto'
  else if Having(Engine) then Result := Result + ': já instalado'
  else Result := Result + ': não vem junto';
  Result := Result + NewLine;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := 'Pasta:' + NewLine + Space + ExpandConstant('{app}') + NewLine + NewLine + 'O que será instalado:' + NewLine + Space + 'Enuncy {#Version}' + NewLine +
    EngineLine('fala', 'Motor de fala, o Whisper', Space, NewLine) + EngineLine('revisor', 'Revisor, o Qwen, opcional', Space, NewLine);
end;

{ Quem está copiando pode ter escolhido pular um arquivo. Aí a instalação não está inteira, e a pessoa fica sabendo. }
procedure FindMissing;
var
  At: Integer;
  Size: Int64;
  Path: String;
begin
  for At := 0 to GetArrayLength(Own) - 1 do begin
    Path := ExpandConstant('{app}\') + Own[At].Name;
    try
      if CompareText(GetSHA256OfFile(Path), Own[At].Hash) <> 0 then Missing := Path;
    except
      Missing := Path;
    end;
    if Missing <> '' then Exit;
  end;
  for At := 0 to GetArrayLength(Engines) - 1 do
    if Bringing(Engines[At].Engine) and (not FileSize64(InstalledEngine(At), Size) or (Size <> Engines[At].Size)) then begin
      Missing := InstalledEngine(At);
      Exit;
    end;
end;

function Whole: Boolean;
begin
  Result := Missing = '';
end;

function GetCustomSetupExitCode: Integer;
begin
  if Whole then Result := 0 else Result := 9;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep <> ssPostInstall then Exit;
  FindMissing;
  if not Whole then
    SuppressibleMsgBox('A instalação não ficou inteira. Falta este arquivo:' + #13#10 + Missing + #13#10#13#10 +
      'Abra este instalador de novo. Os seus textos e escolhas não foram tocados.', mbError, MB_OK, IDOK);
#ifdef TESTING
  StopAt('depois');
#endif
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and Whole and not Having('fala') then
    WizardForm.FinishedLabel.Caption := 'O programa foi instalado, mas falta o motor de fala, e sem ele o Enuncy não dita.' + #13#10#13#10 +
      'Ponha a pasta motores ao lado deste instalador e abra-o de novo.';
end;

{ ---------- remover ---------- }

function AskData: Boolean;
var
  Form: TSetupForm;
  Title, Note: TNewStaticText;
  Keep, Erase: TNewRadioButton;
  Go, Stop: TNewButton;
begin
  Form := CreateCustomForm(440, 214, True, True);
  try
    Form.Caption := 'Remover o Enuncy';
    Title := TNewStaticText.Create(Form);
    Title.Parent := Form;
    Title.SetBounds(ScaleX(20), ScaleY(18), ScaleX(400), ScaleY(20));
    Title.Caption := 'O que fazer com os seus dados nesta conta?';
    Title.Font.Style := [fsBold];
    Keep := TNewRadioButton.Create(Form);
    Keep.Parent := Form;
    Keep.SetBounds(ScaleX(20), ScaleY(48), ScaleX(400), ScaleY(22));
    Keep.Caption := '&Manter';
    Keep.Checked := True;
    Erase := TNewRadioButton.Create(Form);
    Erase.Parent := Form;
    Erase.SetBounds(ScaleX(20), ScaleY(76), ScaleX(400), ScaleY(22));
    Erase.Caption := '&Apagar';
    Note := TNewStaticText.Create(Form);
    Note.Parent := Form;
    Note.AutoSize := False;
    Note.WordWrap := True;
    Note.SetBounds(ScaleX(38), ScaleY(102), ScaleX(382), ScaleY(56));
    Note.Caption := 'Apagar leva as preferências, o dicionário, os comandos, os destinos, o histórico, os rascunhos e as estatísticas. Não há como desfazer.';
    Go := TNewButton.Create(Form);
    Go.Parent := Form;
    Go.SetBounds(ScaleX(236), ScaleY(172), ScaleX(88), ScaleY(26));
    Go.Caption := '&Remover';
    Go.ModalResult := mrOk;
    Go.Default := True;
    Stop := TNewButton.Create(Form);
    Stop.Parent := Form;
    Stop.SetBounds(ScaleX(332), ScaleY(172), ScaleX(88), ScaleY(26));
    Stop.Caption := 'Cancelar';
    Stop.ModalResult := mrCancel;
    Stop.Cancel := True;
    Form.ActiveControl := Keep;
    Result := Form.ShowModal = mrOk;
    EraseData := Result and Erase.Checked;
  finally
    Form.Free;
  end;
end;

function RunKey: String;
begin
#ifdef TESTING
  Result := ExpandConstant('{param:RUN}');
#else
  Result := 'Software\Microsoft\Windows\CurrentVersion\Run';
#endif
end;

{ Tira o início com o Windows que aponta para esta instalação, em toda conta aberta agora. O de outra cópia fica. }
procedure DropStartup;
var
  Accounts: TArrayOfString;
  At: Integer;
  Value: String;
begin
  if not RegGetSubkeyNames(HKEY_USERS, '', Accounts) then Exit;
  for At := 0 to GetArrayLength(Accounts) - 1 do
    if RegQueryStringValue(HKEY_USERS, Accounts[At] + '\' + RunKey, 'Enuncy', Value) and
       (CompareText(Value, '"' + ExpandConstant('{app}\enuncy.exe') + '"') = 0) then
      RegDeleteValue(HKEY_USERS, Accounts[At] + '\' + RunKey, 'Enuncy');
end;

{ O programa apaga, como a pessoa e não como administrador, e só o que ele conhece. }
procedure DropData;
var
  Code: Integer;
begin
  if not Exec(ExpandConstant('{app}\enuncy.exe'), '--erase-data', ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated, Code) then Code := 3;
  Log('Dados: ' + IntToStr(Code));
  if Code = 0 then Exit;
  SuppressibleMsgBox('O programa sai, mas parte dos seus dados continua no computador, em %LOCALAPPDATA%\Enuncy.' + #13#10#13#10 +
    'Um arquivo pode estar em uso, ou ser um atalho para outra pasta. Você pode apagar o que sobrou por lá.', mbInformation, MB_OK, IDOK);
end;

function InitializeUninstall: Boolean;
begin
  FillLists;
#ifdef TESTING
  EraseData := ExpandConstant('{param:DATA}') = 'erase';
#endif
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Fault: String;
begin
  if CurUninstallStep = usAppMutexCheck then begin
    if not UninstallSilent and not AskData then Abort;
    Fault := LeaveProgram('Nada foi removido.');
    if Fault <> '' then begin
      Log(Fault);
      Abort;
    end;
  end;
  if CurUninstallStep = usUninstall then begin
    DropStartup;
    if EraseData then DropData;
  end;
end;

{ Por último, porque o código da lista usa o de cima. }
#include List
