unit uStrataMacroAssist;

// Colors and completion of Geant4 commands in a TSynEdit, shared by the macro editor and the command boxes

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Forms, Controls, Graphics, LCLType, SynEdit, SynEditTypes,
  SynEditKeyCmds, SynCompletion, uStrataCommands, uSynStrataMacro;

type
  TStrataAssistQuery = function: Boolean of object;
  TStrataAssistNotify = procedure(const AText: String) of object;

  { TStrataMacroAssist }

  TStrataMacroAssist = class(TComponent)
  private
    FEditor: TSynEdit;
    FTree: TStrataCommandTree;        // not owned
    FHighlighter: TSynStrataMacroSyn;
    FCompletion: TSynCompletion;
    FKnownMaterials: TStrings;        // what the engine offers, not owned
    FMaterials: TStringList;          // those plus the ones the text creates
    FSlashTyped: Boolean;             // the change under way is a typed '/'
    FSpaceTyped: Boolean;             // the change under way is a typed space
    FReadFailed: Boolean;             // reading the tree failed; '/' stops trying
    FOnNeedCommands: TStrataAssistQuery;
    FCanComplete: TStrataAssistQuery;
    FOnStatus: TStrataAssistNotify;
    procedure SetTree(AValue: TStrataCommandTree);
    procedure DoStatus(const AText: String);
    procedure CollectMaterials;
    procedure EditorKeyDown(Sender: TObject; var Key: Word; Shift: TShiftState);
    procedure EditorKeyPress(Sender: TObject; var UTF8Key: TUTF8Char);
    procedure AsyncComplete(Data: PtrInt);
    procedure ListKeyPress(Sender: TObject; var UTF8Key: TUTF8Char);
    procedure CompletionAccepted(var Value: string; SourceValue: string;
      var SourceStart, SourceEnd: TPoint; KeyChar: TUTF8Char; Shift: TShiftState);
  public
    constructor Create(AOwner: TComponent; AEditor: TSynEdit); reintroduce;
    destructor Destroy; override;
    // Call from the editor's OnChange: a typed '/' or space offers the next choices
    procedure TextChanged;
    procedure ShowCompletion(ASilent: Boolean = False);
    property Editor: TSynEdit read FEditor;
    property Tree: TStrataCommandTree read FTree write SetTree;
    property KnownMaterials: TStrings read FKnownMaterials write FKnownMaterials;
    // Asked when the tree is empty; nil means the list is never fetched
    property OnNeedCommands: TStrataAssistQuery read FOnNeedCommands write FOnNeedCommands;
    // Asked before every completion; nil means always
    property CanComplete: TStrataAssistQuery read FCanComplete write FCanComplete;
    property OnStatus: TStrataAssistNotify read FOnStatus write FOnStatus;
  end;

// The keys, mouse actions and fixed-width font every macro box uses
procedure StrataMacroEditorSetup(AEditor: TSynEdit);

implementation

procedure StrataMacroEditorSetup(AEditor: TSynEdit);
begin
  // A SynEdit read from a form file gets only the keys the file lists
  AEditor.SetDefaultKeystrokes;
  AEditor.ResetMouseActions;
  // A fixed-width face that every platform has, smoothed
  {$IFDEF DARWIN}
  AEditor.Font.Name := 'Menlo';
  AEditor.Font.Size := 13;
  {$ELSE}
  {$IFDEF WINDOWS}
  AEditor.Font.Name := 'Consolas';
  AEditor.Font.Size := 11;
  {$ELSE}
  AEditor.Font.Name := 'Monospace';
  AEditor.Font.Size := 11;
  {$ENDIF}
  {$ENDIF}
  AEditor.Font.Quality := fqCleartypeNatural;
end;

{ TStrataMacroAssist }

constructor TStrataMacroAssist.Create(AOwner: TComponent; AEditor: TSynEdit);
begin
  inherited Create(AOwner);
  FEditor := AEditor;
  FMaterials := TStringList.Create;
  FMaterials.Sorted := True;
  FMaterials.Duplicates := dupIgnore;
  FHighlighter := TSynStrataMacroSyn.Create(Self);
  FEditor.Highlighter := FHighlighter;
  // The list is shown by the assist, which knows what a word is here
  FCompletion := TSynCompletion.Create(Self);
  FCompletion.Editor := FEditor;
  FCompletion.ShortCut := 0;
  FCompletion.EndOfTokenChr := '"';
  FCompletion.OnCodeCompletion := @CompletionAccepted;
  FCompletion.OnUTF8KeyPress := @ListKeyPress;
  FEditor.OnKeyDown := @EditorKeyDown;
  FEditor.OnUTF8KeyPress := @EditorKeyPress;
end;

destructor TStrataMacroAssist.Destroy;
begin
  Application.RemoveAsyncCalls(Self);
  if Assigned(FEditor) and (FEditor.Highlighter = FHighlighter) then
    FEditor.Highlighter := nil;
  FreeAndNil(FMaterials);
  inherited Destroy;
end;

procedure TStrataMacroAssist.SetTree(AValue: TStrataCommandTree);
begin
  FTree := AValue;
  FHighlighter.Tree := AValue;
  FReadFailed := False;
  FEditor.Invalidate;
end;

procedure TStrataMacroAssist.DoStatus(const AText: String);
begin
  if Assigned(FOnStatus) then FOnStatus(AText);
end;

procedure TStrataMacroAssist.EditorKeyDown(Sender: TObject; var Key: Word; Shift: TShiftState);
begin
  if (Key = VK_SPACE) and (ssCtrl in Shift) then
  begin
    Key := 0;
    ShowCompletion;
  end;
end;

procedure TStrataMacroAssist.EditorKeyPress(Sender: TObject; var UTF8Key: TUTF8Char);
begin
  FSlashTyped := UTF8Key = '/';
  FSpaceTyped := UTF8Key = ' ';
end;

procedure TStrataMacroAssist.TextChanged;
var
  start: Integer;
  prefix: String;
begin
  // A '/' typed in the command word offers the next level
  if FSlashTyped then
  begin
    FSlashTyped := False;
    if StrataWordAt(FEditor.LineText, FEditor.LogicalCaretXY.X, start, prefix) = 0 then
      Application.QueueAsyncCall(@AsyncComplete, 1);
  end;
  // A space after the command offers the next parameter's choices
  if FSpaceTyped then
  begin
    FSpaceTyped := False;
    if StrataWordAt(FEditor.LineText, FEditor.LogicalCaretXY.X, start, prefix) > 0 then
      Application.QueueAsyncCall(@AsyncComplete, 2);
  end;
end;

// The materials the engine knows, and those the text creates
procedure TStrataMacroAssist.CollectMaterials;
var
  i: Integer;
  words: TStringList;
  starts: TStringArray;
begin
  FMaterials.Clear;
  if Assigned(FKnownMaterials) then FMaterials.AddStrings(FKnownMaterials);
  words := TStringList.Create;
  try
    for i := 0 to FEditor.Lines.Count - 1 do
    begin
      StrataMacroWords(FEditor.Lines[i], words, starts);
      if (words.Count > 1) and (words[0] = '/strata/material/create') then
        FMaterials.Add(words[1]);
    end;
  finally
    words.Free;
  end;
end;

// What can be typed where the caret is, in a list under it
procedure TStrataMacroAssist.ShowCompletion(ASilent: Boolean);
var
  line, prefix: String;
  caret, start: Integer;
  p: TPoint;
  kept: TStrings;
begin
  if FEditor.ReadOnly or (FTree = nil) then Exit;
  if Assigned(FCanComplete) and (not FCanComplete()) then Exit;
  if (FTree.Count = 0) and Assigned(FOnNeedCommands) then
  begin
    // Typing does not retry what already failed; asking for it does
    if ASilent and FReadFailed then Exit;
    DoStatus('Reading the list of Geant4 commands...');
    FReadFailed := not FOnNeedCommands();
    if FReadFailed then Exit;
  end;
  if FTree.Count = 0 then Exit;
  if FCompletion.IsActive then FCompletion.Deactivate;
  line := FEditor.LineText;
  caret := FEditor.LogicalCaretXY.X;
  CollectMaterials;
  FCompletion.ItemList.Clear;
  // The tree is shared, so it only borrows this box's materials
  kept := FTree.Materials;
  FTree.Materials := FMaterials;
  try
    FTree.Complete(line, caret, FCompletion.ItemList, start);
  finally
    FTree.Materials := kept;
  end;
  if FCompletion.ItemList.Count = 0 then
  begin
    if not ASilent then DoStatus('Nothing to complete here');
    Exit;
  end;
  prefix := Copy(line, start, caret - start);
  p := FEditor.ClientToScreen(Point(FEditor.CaretXPix,
    FEditor.CaretYPix + FEditor.LineHeight + 1));
  FCompletion.Execute(prefix, p.X, p.Y);
end;

procedure TStrataMacroAssist.AsyncComplete(Data: PtrInt);
begin
  // A space only offers what is known, it does not start an engine
  if (Data = 2) and ((FTree = nil) or (FTree.Count = 0)) then Exit;
  if FEditor.IsVisible and FEditor.Focused then ShowCompletion(Data <> 0);
end;

// With the list open, only letters and digits filter it; '/' goes down a level and a space closes it
procedure TStrataMacroAssist.ListKeyPress(Sender: TObject; var UTF8Key: TUTF8Char);
begin
  if (Length(UTF8Key) <> 1) or (UTF8Key[1] < ' ') or
     (UTF8Key[1] in ['a'..'z', 'A'..'Z', '0'..'9', '_']) then Exit;
  if UTF8Key = '/' then
  begin
    FCompletion.Deactivate;
    FSlashTyped := True;
    FEditor.CommandProcessor(ecChar, UTF8Key, nil);
  end
  else if UTF8Key = ' ' then
  begin
    FCompletion.Deactivate;
    FSpaceTyped := True;
    FEditor.CommandProcessor(ecChar, UTF8Key, nil);
  end
  else
  begin
    FEditor.CommandProcessor(ecChar, UTF8Key, nil);
    FCompletion.CurrentString := FCompletion.CurrentString + UTF8Key;
  end;
  UTF8Key := '';
end;

// A directory chosen from the list opens the next level
procedure TStrataMacroAssist.CompletionAccepted(var Value: string; SourceValue: string;
  var SourceStart, SourceEnd: TPoint; KeyChar: TUTF8Char; Shift: TShiftState);
begin
  if (Value <> '') and (Value[Length(Value)] = '/') then
    Application.QueueAsyncCall(@AsyncComplete, 0);
end;

end.
