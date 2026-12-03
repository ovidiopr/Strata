{==============================================================================
  StrataIbandlCheck: the IBANDL index and the table suggestions.

  Run from pascal or pascal/tests, so that the folder in the source tree is
  found:   build/StrataIbandlCheck
==============================================================================}
program StrataIbandlCheck;

{$mode objfpc}{$H+}

uses
  Classes, SysUtils, Math, uStrataIbandl;

var
  Failures: Integer = 0;
  Checks: Integer = 0;

procedure Check(const AWhat: String; AOk: Boolean);
begin
  Inc(Checks);
  if AOk then WriteLn('ok    ', AWhat)
  else
  begin
    WriteLn('FAIL  ', AWhat);
    Inc(Failures);
  end;
end;

function Suggested(const T: TStrataIbandlTables; const C: TStrataIbandlCandidates;
  AZ2, AA2: Integer): Integer;
var
  i: Integer;
begin
  for i := 0 to High(C) do
    if C[i].Suggested and (T[C[i].Index].Z2 = AZ2) and (T[C[i].Index].A2 = AA2) then
      Exit(C[i].Index);
  Result := -1;
end;

var
  folder: String;
  T: TStrataIbandlTables;
  C: TStrataIbandlCandidates;
  i, k, z, a, best: Integer;
  ok: Boolean;
begin
  folder := StrataIbandlFolder(['..' + PathDelim + 'data', '..' + PathDelim + '..' + PathDelim + 'data']);
  Check('the folder of the source tree is found', folder <> '');
  Check('index.tsv reads', StrataLoadIbandlIndex(folder, T));
  with TStringList.Create do
  try
    LoadFromFile(folder + PathDelim + 'index.tsv');
    Check(Format('every line of index.tsv is read (%d tables)', [Length(T)]),
          (Length(T) = Count - 1) and (Length(T) > 1000));
  finally
    Free;
  end;
  ok := True;
  for i := 0 to High(T) do
    if not FileExists(folder + PathDelim + T[i].Path) then ok := False;
  Check('every listed file exists', ok);

  Check('alpha is Z 2, A 4', StrataIbandlProjectile('alpha', 0, 0, z, a) and (z = 2) and (a = 4));
  Check('an ion takes its Z and A', StrataIbandlProjectile('ion', 3, 7, z, a) and (z = 3) and (a = 7));
  Check('a gamma has no tables', not StrataIbandlProjectile('gamma', 0, 0, z, a));

  // He at 2.5 MeV, 170 deg, on SiO2
  C := StrataIbandlCandidates(T, 2, 4, [8, 14], 2500, 170);
  best := Suggested(T, C, 8, 16);
  Check('a 16O table is suggested', best >= 0);
  if best >= 0 then
  begin
    WriteLn('      16O: ', T[best].Path, ' at ', T[best].Theta:0:1, ' deg, ',
            T[best].EMin:0:0, '-', T[best].EMax:0:0, ' keV');
    Check('it covers 2.5 MeV within 2 deg of 170',
          (T[best].EMin <= 2500) and (T[best].EMax >= 2500) and (Abs(T[best].Theta - 170) <= 2));
    ok := True;
    for i := 0 to High(C) do
      if C[i].Covers and (T[C[i].Index].Z2 = 8) and (T[C[i].Index].A2 = 16)
         and (Abs(T[C[i].Index].Theta - 170) < Abs(T[best].Theta - 170) - 1e-9) then ok := False;
    Check('no covering 16O table is closer in angle', ok);
  end;
  ok := True;
  for i := 0 to High(C) do
    if (T[C[i].Index].Z1 <> 2) or (T[C[i].Index].A1 <> 4) or not (T[C[i].Index].Z2 in [8, 14]) then ok := False;
  Check('only alpha tables on O and Si are offered', ok and (Length(C) > 0));
  k := 0;
  for i := 0 to High(C) do
    if C[i].Suggested then Inc(k);
  Check('at most one suggestion per target', k <= 6);

  // A natural table is dropped when an isotope of the element has one
  ok := True;
  for i := 0 to High(C) do
    if C[i].Suggested and (T[C[i].Index].A2 = 0)
       and (Suggested(T, C, T[C[i].Index].Z2, 16) >= 0) then ok := False;
  Check('no natural O table beside a 16O one', ok);

  // Nothing within 2 deg of 60 deg
  C := StrataIbandlCandidates(T, 2, 4, [8], 2500, 60);
  k := 0;
  for i := 0 to High(C) do
    if C[i].Suggested then Inc(k);
  Check('nothing is suggested far from every table angle', (Length(C) > 0) and (k = 0));

  // Protons on natural Si, where only natural tables may exist
  C := StrataIbandlCandidates(T, 1, 1, [14], 3000, 170);
  Check('protons on Si have candidates', Length(C) > 0);

  WriteLn;
  WriteLn(Checks, ' checks, ', Failures, ' failures');
  if Failures = 0 then WriteLn('PASSED') else
  begin
    WriteLn('FAILED');
    Halt(1);
  end;
end.
