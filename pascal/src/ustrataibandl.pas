{==============================================================================
  uStrataIbandl: the IBANDL cross-section tables installed with Strata.

  data/ibandl/index.tsv lists what each table covers.  For a beam, a detector
  angle and the elements of the sample, the candidates are ranked and the
  best table for each target nuclide is suggested: one that covers the beam
  energy, at an angle within kStrataIbandlMaxAngle of the detector's.  A
  table for the natural element is only suggested when no isotope of that
  element has one, since it would cover the isotope tables.
==============================================================================}
unit uStrataIbandl;

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Math;

var
  // Set in the preferences; empty for the tables installed with Strata
  StrataIbandlUserFolder: String = '';

const
  kStrataIbandlPrefix = 'ibandl:';
  kStrataIbandlMaxAngle = 2.0;   // deg, as the engine's Strata_RBS_0002 warning

type
  TStrataIbandlTable = record
    Path: String;            // inside the IBANDL folder, e.g. o6a/o6aa0x.r33
    Z1, A1, Z2, A2: Integer; // A2 = 0 for the natural element
    Theta: Double;           // deg
    EMin, EMax: Double;      // keV
    Points: Integer;
    Units: String;
    Source: String;
  end;
  TStrataIbandlTables = array of TStrataIbandlTable;

  TStrataIbandlCandidate = record
    Index: Integer;          // into the tables
    Covers: Boolean;         // the beam energy is inside the table
    Suggested: Boolean;
  end;
  TStrataIbandlCandidates = array of TStrataIbandlCandidate;

// The folder: the preference, STRATA_IBANDL, then beside, in ../Resources, ../share/strata or ../../share/strata of each given folder
function StrataIbandlFolder(const ABaseDirs: array of String): String;

// Reads index.tsv of AFolder; false if it is missing
function StrataLoadIbandlIndex(const AFolder: String; out ATables: TStrataIbandlTables): Boolean;

// Projectile Z and A of a beam particle; false if no table can be for it
function StrataIbandlProjectile(const AParticle: String; AIonZ, AIonA: Integer;
  out AZ, AA: Integer): Boolean;

// Ranked candidates for the elements AZ2 of the sample, with the suggestions marked
function StrataIbandlCandidates(const ATables: TStrataIbandlTables; AZ1, AA1: Integer;
  const AZ2: array of Integer; AEnergy, ATheta: Double): TStrataIbandlCandidates;

// e.g. 16O, or O for the natural element
function StrataIbandlTargetName(const ATable: TStrataIbandlTable): String;

implementation

const
  kSymbols: array[1..92] of String = (
    'H', 'He', 'Li', 'Be', 'B', 'C', 'N', 'O', 'F', 'Ne', 'Na', 'Mg', 'Al', 'Si', 'P', 'S',
    'Cl', 'Ar', 'K', 'Ca', 'Sc', 'Ti', 'V', 'Cr', 'Mn', 'Fe', 'Co', 'Ni', 'Cu', 'Zn', 'Ga',
    'Ge', 'As', 'Se', 'Br', 'Kr', 'Rb', 'Sr', 'Y', 'Zr', 'Nb', 'Mo', 'Tc', 'Ru', 'Rh', 'Pd',
    'Ag', 'Cd', 'In', 'Sn', 'Sb', 'Te', 'I', 'Xe', 'Cs', 'Ba', 'La', 'Ce', 'Pr', 'Nd', 'Pm',
    'Sm', 'Eu', 'Gd', 'Tb', 'Dy', 'Ho', 'Er', 'Tm', 'Yb', 'Lu', 'Hf', 'Ta', 'W', 'Re', 'Os',
    'Ir', 'Pt', 'Au', 'Hg', 'Tl', 'Pb', 'Bi', 'Po', 'At', 'Rn', 'Fr', 'Ra', 'Ac', 'Th', 'Pa', 'U');

function StrataIbandlFolder(const ABaseDirs: array of String): String;
var
  i, k: Integer;
  base: String;
  tries: array[0..3] of String;
begin
  Result := StrataIbandlUserFolder;
  if (Result <> '') and FileExists(IncludeTrailingPathDelimiter(Result) + 'index.tsv') then
    Exit(ExcludeTrailingPathDelimiter(Result));
  Result := GetEnvironmentVariable('STRATA_IBANDL');
  if (Result <> '') and DirectoryExists(Result) then Exit(ExcludeTrailingPathDelimiter(Result));
  for i := 0 to High(ABaseDirs) do
  begin
    base := ExcludeTrailingPathDelimiter(ABaseDirs[i]);
    if base = '' then Continue;
    tries[0] := base + PathDelim + 'ibandl';
    tries[1] := base + PathDelim + '..' + PathDelim + 'Resources' + PathDelim + 'ibandl';
    tries[2] := base + PathDelim + '..' + PathDelim + 'share' + PathDelim + 'strata' + PathDelim + 'ibandl';
    tries[3] := base + PathDelim + '..' + PathDelim + '..' + PathDelim + 'share' + PathDelim
                + 'strata' + PathDelim + 'ibandl';
    for k := 0 to High(tries) do
      if FileExists(tries[k] + PathDelim + 'index.tsv') then
        Exit(ExpandFileName(tries[k]));
  end;
  Result := '';
end;

// Tab-separated cells, quotes and all
procedure SplitTabs(const ALine: String; ACells: TStrings);
var
  start, k: Integer;
begin
  ACells.Clear;
  start := 1;
  for k := 1 to Length(ALine) + 1 do
    if (k > Length(ALine)) or (ALine[k] = #9) then
    begin
      ACells.Add(Copy(ALine, start, k - start));
      start := k + 1;
    end;
end;

function StrataLoadIbandlIndex(const AFolder: String; out ATables: TStrataIbandlTables): Boolean;
var
  lines, cells: TStringList;
  i, n: Integer;
  fs: TFormatSettings;
begin
  ATables := nil;
  Result := FileExists(AFolder + PathDelim + 'index.tsv');
  if not Result then Exit;
  fs := DefaultFormatSettings;
  fs.DecimalSeparator := '.';
  lines := TStringList.Create;
  cells := TStringList.Create;
  try
    lines.LoadFromFile(AFolder + PathDelim + 'index.tsv');
    SetLength(ATables, lines.Count);
    n := 0;
    for i := 0 to lines.Count - 1 do
    begin
      if (lines[i] = '') or (lines[i][1] = '#') then Continue;
      SplitTabs(lines[i], cells);
      if cells.Count < 11 then Continue;
      with ATables[n] do
      begin
        Path := cells[0];
        Z1 := StrToIntDef(cells[1], 0);
        A1 := StrToIntDef(cells[2], 0);
        Z2 := StrToIntDef(cells[3], 0);
        A2 := StrToIntDef(cells[4], 0);
        Theta := StrToFloatDef(cells[5], 0, fs);
        EMin := StrToFloatDef(cells[6], 0, fs);
        EMax := StrToFloatDef(cells[7], 0, fs);
        Points := StrToIntDef(cells[8], 0);
        Units := cells[9];
        Source := cells[10];
      end;
      Inc(n);
    end;
    SetLength(ATables, n);
  finally
    lines.Free;
    cells.Free;
  end;
end;

function StrataIbandlProjectile(const AParticle: String; AIonZ, AIonA: Integer;
  out AZ, AA: Integer): Boolean;
var
  p: String;
begin
  p := LowerCase(Trim(AParticle));
  AZ := 0;
  AA := 0;
  if p = 'proton' then begin AZ := 1; AA := 1; end
  else if p = 'deuteron' then begin AZ := 1; AA := 2; end
  else if p = 'triton' then begin AZ := 1; AA := 3; end
  else if p = 'he3' then begin AZ := 2; AA := 3; end
  else if p = 'alpha' then begin AZ := 2; AA := 4; end
  else if p = 'ion' then begin AZ := AIonZ; AA := AIonA; end;
  Result := (AZ > 0) and (AA > 0);
end;

function StrataIbandlTargetName(const ATable: TStrataIbandlTable): String;
begin
  if (ATable.Z2 >= 1) and (ATable.Z2 <= 92) then Result := kSymbols[ATable.Z2]
  else Result := IntToStr(ATable.Z2);
  if ATable.A2 > 0 then Result := IntToStr(ATable.A2) + Result;
end;

function StrataIbandlCandidates(const ATables: TStrataIbandlTables; AZ1, AA1: Integer;
  const AZ2: array of Integer; AEnergy, ATheta: Double): TStrataIbandlCandidates;
var
  i, j, k, n: Integer;
  t: TStrataIbandlCandidate;
  hasIsotope: Boolean;

  function Wanted(AZ: Integer): Boolean;
  var
    m: Integer;
  begin
    for m := 0 to High(AZ2) do
      if AZ2[m] = AZ then Exit(True);
    Result := False;
  end;

  // True when a should come before b: same target together, then coverage, angle, lowest energy, points
  function Before(const a, b: TStrataIbandlCandidate): Boolean;
  var
    ta, tb: TStrataIbandlTable;
    da, db: Double;
  begin
    ta := ATables[a.Index];
    tb := ATables[b.Index];
    if ta.Z2 <> tb.Z2 then Exit(ta.Z2 < tb.Z2);
    if ta.A2 <> tb.A2 then Exit((ta.A2 <> 0) and ((tb.A2 = 0) or (ta.A2 < tb.A2)));
    if a.Covers <> b.Covers then Exit(a.Covers);
    da := Abs(ta.Theta - ATheta);
    db := Abs(tb.Theta - ATheta);
    if Abs(da - db) > 1e-9 then Exit(da < db);
    if ta.EMin <> tb.EMin then Exit(ta.EMin < tb.EMin);
    Result := ta.Points > tb.Points;
  end;

begin
  Result := nil;
  n := 0;
  SetLength(Result, Length(ATables));
  for i := 0 to High(ATables) do
    if (ATables[i].Z1 = AZ1) and (ATables[i].A1 = AA1) and Wanted(ATables[i].Z2) then
    begin
      Result[n].Index := i;
      Result[n].Covers := (ATables[i].EMin <= AEnergy) and (AEnergy <= ATables[i].EMax);
      Result[n].Suggested := False;
      Inc(n);
    end;
  SetLength(Result, n);

  // Insertion sort: a few hundred entries at most
  for i := 1 to n - 1 do
  begin
    t := Result[i];
    j := i - 1;
    while (j >= 0) and Before(t, Result[j]) do
    begin
      Result[j + 1] := Result[j];
      Dec(j);
    end;
    Result[j + 1] := t;
  end;

  // The first of each target, if it is good enough
  for i := 0 to n - 1 do
    if (i = 0) or (ATables[Result[i].Index].Z2 <> ATables[Result[i - 1].Index].Z2)
       or (ATables[Result[i].Index].A2 <> ATables[Result[i - 1].Index].A2) then
      Result[i].Suggested := Result[i].Covers
        and (Abs(ATables[Result[i].Index].Theta - ATheta) <= kStrataIbandlMaxAngle);

  // A natural-element table only where no isotope of the element was suggested
  for i := 0 to n - 1 do
    if Result[i].Suggested and (ATables[Result[i].Index].A2 = 0) then
    begin
      hasIsotope := False;
      for k := 0 to n - 1 do
        if Result[k].Suggested and (ATables[Result[k].Index].Z2 = ATables[Result[i].Index].Z2)
           and (ATables[Result[k].Index].A2 > 0) then hasIsotope := True;
      if hasIsotope then Result[i].Suggested := False;
    end;
end;

end.
