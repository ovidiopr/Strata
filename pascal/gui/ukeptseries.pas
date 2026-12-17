unit uKeptSeries;

//==============================================================================
//  Kept copies of a histogram, drawn over the same histogram of later runs
//
//  /strata/analysis/h1/keep makes the copies; the Histograms and RBS tabs
//  both draw them with these routines, and both send the same commands
//==============================================================================

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Graphics, TAGraph, TASeries, uStrataEngine;

type
  TKeptSeries = array of TLineSeries;

  // Fills one series from one copy; nil fills the centres and heights as they are
  TKeptFill = procedure(const ACopy: TStrataKeptHistogram; ASeries: TLineSeries) of object;

// The copies of one histogram, in the order they were kept
function KeptOf(const AAll: TStrataKeptHistograms; AId: Integer): TStrataKeptHistograms;

// One series per copy, refilled when the copies are the same as last time and made again otherwise
procedure ShowKept(AChart: TChart; var ASeries: TKeptSeries;
                   const ACopies: TStrataKeptHistograms; AFill: TKeptFill);

// The command that keeps h1[AId], with the label in quotes when it has one
function KeepCommand(AId: Integer; const ALabel: String): String;

// The command that removes the copies of h1[AId]
function ClearKeptCommand(AId: Integer): String;

implementation

const
  kKeptColors: array[0..5] of TColor = (clMaroon, clGreen, clPurple, clOlive, clTeal, clGray);

function KeptOf(const AAll: TStrataKeptHistograms; AId: Integer): TStrataKeptHistograms;
var
  i, n: Integer;
begin
  Result := nil;
  n := 0;
  SetLength(Result, Length(AAll));
  for i := 0 to High(AAll) do
    if AAll[i].Id = AId then
    begin
      Result[n] := AAll[i];
      Inc(n);
    end;
  SetLength(Result, n);
end;

function SeriesTitle(const ACopy: TStrataKeptHistogram): String;
begin
  Result := 'kept: ' + ACopy.Label_;
end;

procedure Fill(const ACopy: TStrataKeptHistogram; ASeries: TLineSeries; AFill: TKeptFill);
var
  i: Integer;
begin
  ASeries.BeginUpdate;
  try
    ASeries.Clear;
    if Assigned(AFill) then
      AFill(ACopy, ASeries)
    else
      for i := 0 to High(ACopy.Y) do ASeries.AddXY(ACopy.X[i], ACopy.Y[i]);
  finally
    ASeries.EndUpdate;
  end;
end;

procedure ShowKept(AChart: TChart; var ASeries: TKeptSeries;
                   const ACopies: TStrataKeptHistograms; AFill: TKeptFill);
var
  i: Integer;
  same: Boolean;
  s: TLineSeries;
begin
  same := Length(ASeries) = Length(ACopies);
  for i := 0 to High(ASeries) do
    if same and (ASeries[i].Title <> SeriesTitle(ACopies[i])) then same := False;

  if not same then
  begin
    for i := 0 to High(ASeries) do ASeries[i].Free;
    SetLength(ASeries, Length(ACopies));
    for i := 0 to High(ACopies) do
    begin
      s := TLineSeries.Create(AChart);
      s.Title := SeriesTitle(ACopies[i]);
      s.LinePen.Color := kKeptColors[i mod Length(kKeptColors)];
      s.LinePen.Width := 2;
      AChart.AddSeries(s);
      ASeries[i] := s;
    end;
  end;

  for i := 0 to High(ACopies) do Fill(ACopies[i], ASeries[i], AFill);
end;

function KeepCommand(AId: Integer; const ALabel: String): String;
var
  name: String;
begin
  // Quotes inside the label would end it early, so they are dropped
  name := Trim(StringReplace(ALabel, '"', '', [rfReplaceAll]));
  Result := Format('/strata/analysis/h1/keep %d', [AId]);
  if name <> '' then Result := Result + ' "' + name + '"';
end;

function ClearKeptCommand(AId: Integer): String;
begin
  Result := Format('/strata/analysis/h1/clearKept %d', [AId]);
end;

end.
