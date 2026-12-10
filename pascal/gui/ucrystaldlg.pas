{==============================================================================
  uCrystalDlg.pas: the crystal of one layer -- structure, channeling axis,
  orientation and the profile of displaced atoms.
==============================================================================}

unit uCrystalDlg;

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Forms, Controls, Graphics, Dialogs, StdCtrls, ExtCtrls,
  Grids, Spin, ButtonPanel, uStrataConfig;

const
  // The crystals the engine has built in
  kStrataCrystals: array[0..4] of String = ('Si', 'Ge', 'C', 'W', 'quartz');

type

  { TCrystalDlg }

  TCrystalDlg = class(TForm)
    btnAddPoint: TButton;
    btnLoadPoints: TButton;
    btnRemovePoint: TButton;
    ButtonPanel: TButtonPanel;
    cbCrystal: TComboBox;
    fseAzimuth: TFloatSpinEdit;
    fseTilt: TFloatSpinEdit;
    lblAxis: TLabel;
    lblAzimuth: TLabel;
    lblCrystal: TLabel;
    lblDefects: TLabel;
    lblInfo: TLabel;
    lblTilt: TLabel;
    OpenDialog: TOpenDialog;
    pnlCrystal: TPanel;
    pnlPoints: TPanel;
    seAxisU: TSpinEdit;
    seAxisV: TSpinEdit;
    seAxisW: TSpinEdit;
    sgDefects: TStringGrid;

    procedure btnAddPointClick(Sender: TObject);
    procedure btnLoadPointsClick(Sender: TObject);
    procedure btnRemovePointClick(Sender: TObject);
    procedure FormCloseQuery(Sender: TObject; var CanClose: Boolean);
    procedure FormCreate(Sender: TObject);
  private
    FPoints: TStrataDefectPoints;
    procedure SetLayer(const ADef: TStrataLayerDef);
    procedure GetLayer(var ADef: TStrataLayerDef);
    function ReadPoints(out ABadRow: Integer): Boolean;
  public
    // Edits the crystal of layer AIndex, false if cancelled; once initialized only tilt and defects change
    function Execute(var ADef: TStrataLayerDef; AIndex: Integer; AInitialized: Boolean): Boolean;
  end;

// What the layer grid shows for a layer's crystal
function CrystalSummary(const ADef: TStrataLayerDef): String;

var
  CrystalDlg: TCrystalDlg;

implementation

{$R *.lfm}

function CrystalSummary(const ADef: TStrataLayerDef): String;
begin
  if ADef.Crystal = '' then Exit('');
  Result := Format('%s [%d %d %d]', [ADef.Crystal, ADef.Axis[0], ADef.Axis[1], ADef.Axis[2]]);
  if ADef.Tilt <> 0 then
    Result := Result + Format(', tilt %s deg', [StrataNumToText(ADef.Tilt)]);
  if Length(ADef.Defects) > 0 then
    Result := Result + ', damaged';
end;

{ TCrystalDlg }

procedure TCrystalDlg.FormCreate(Sender: TObject);
var
  crystal: String;
begin
  cbCrystal.Items.Clear;
  cbCrystal.Items.Add('none (amorphous)');
  for crystal in kStrataCrystals do cbCrystal.Items.Add(crystal);
  cbCrystal.ItemIndex := 0;
end;

function TCrystalDlg.Execute(var ADef: TStrataLayerDef; AIndex: Integer; AInitialized: Boolean): Boolean;
begin
  Caption := Format('Crystal of layer %d', [AIndex]);
  if AInitialized then
    lblInfo.Caption := 'The engine is initialised: a change of crystal or axis needs a new '
      + 'initialisation; the orientation and the displaced atoms apply from the next run.'
  else
    lblInfo.Caption := 'Light ions near the axis are followed in the crystal''s potential. '
      + 'Give the layer the crystal''s material and density.';
  SetLayer(ADef);
  Result := ShowModal = mrOK;
  if Result then GetLayer(ADef);
end;

procedure TCrystalDlg.SetLayer(const ADef: TStrataLayerDef);
var
  i: Integer;
begin
  cbCrystal.ItemIndex := 0;
  for i := 0 to High(kStrataCrystals) do
    if kStrataCrystals[i] = ADef.Crystal then cbCrystal.ItemIndex := i + 1;
  seAxisU.Value := ADef.Axis[0];
  seAxisV.Value := ADef.Axis[1];
  seAxisW.Value := ADef.Axis[2];
  fseTilt.Value := ADef.Tilt;
  fseAzimuth.Value := ADef.Azimuth;
  sgDefects.RowCount := Length(ADef.Defects) + sgDefects.FixedRows;
  for i := 0 to High(ADef.Defects) do
  begin
    sgDefects.Cells[0, i + 1] := StrataNumToText(ADef.Defects[i].Depth);
    sgDefects.Cells[1, i + 1] := StrataNumToText(ADef.Defects[i].Fraction);
  end;
end;

procedure TCrystalDlg.GetLayer(var ADef: TStrataLayerDef);
begin
  if cbCrystal.ItemIndex > 0 then
    ADef.Crystal := kStrataCrystals[cbCrystal.ItemIndex - 1]
  else
    ADef.Crystal := '';
  ADef.Axis[0] := seAxisU.Value;
  ADef.Axis[1] := seAxisV.Value;
  ADef.Axis[2] := seAxisW.Value;
  ADef.Tilt := fseTilt.Value;
  ADef.Azimuth := fseAzimuth.Value;
  ADef.Defects := Copy(FPoints);
end;

// Rows left empty are ignored; anything else has to be a valid point
function TCrystalDlg.ReadPoints(out ABadRow: Integer): Boolean;
var
  i, k: Integer;
  depth, fraction: Double;
begin
  ABadRow := 0;
  SetLength(FPoints, 0);
  for i := sgDefects.FixedRows to sgDefects.RowCount - 1 do
  begin
    if (Trim(sgDefects.Cells[0, i]) = '') and (Trim(sgDefects.Cells[1, i]) = '') then Continue;
    depth := StrataTextToNum(sgDefects.Cells[0, i], -1);
    fraction := StrataTextToNum(sgDefects.Cells[1, i], -1);
    if (depth < 0) or (fraction < 0) or (fraction > 1) then
    begin
      ABadRow := i;
      Exit(False);
    end;
    k := Length(FPoints);
    SetLength(FPoints, k + 1);
    FPoints[k].Depth := depth;
    FPoints[k].Fraction := fraction;
  end;
  Result := True;
end;

// OK only closes the dialog when the axis and every point are valid
procedure TCrystalDlg.FormCloseQuery(Sender: TObject; var CanClose: Boolean);
var
  bad: Integer;
begin
  if ModalResult <> mrOK then Exit;
  if (cbCrystal.ItemIndex > 0) and (seAxisU.Value = 0) and (seAxisV.Value = 0)
     and (seAxisW.Value = 0) then
  begin
    MessageDlg('Strata', 'The axis [0 0 0] has no direction.', mtError, [mbOK], 0);
    CanClose := False;
  end
  else if not ReadPoints(bad) then
  begin
    MessageDlg('Strata', Format('Row %d: the depth must be positive and the fraction '
               + 'between 0 and 1.', [bad]), mtError, [mbOK], 0);
    CanClose := False;
  end;
end;

procedure TCrystalDlg.btnAddPointClick(Sender: TObject);
begin
  sgDefects.RowCount := sgDefects.RowCount + 1;
  sgDefects.Row := sgDefects.RowCount - 1;
end;

procedure TCrystalDlg.btnRemovePointClick(Sender: TObject);
begin
  if sgDefects.Row >= sgDefects.FixedRows then sgDefects.DeleteRow(sgDefects.Row);
end;

procedure TCrystalDlg.btnLoadPointsClick(Sender: TObject);
var
  points: TStrataDefectPoints;
  error: String;
  i: Integer;
begin
  if not OpenDialog.Execute then Exit;
  if not StrataReadDefectFile(OpenDialog.FileName, points, error) then
  begin
    MessageDlg('Strata', error, mtError, [mbOK], 0);
    Exit;
  end;
  sgDefects.RowCount := Length(points) + sgDefects.FixedRows;
  for i := 0 to High(points) do
  begin
    sgDefects.Cells[0, i + 1] := StrataNumToText(points[i].Depth);
    sgDefects.Cells[1, i + 1] := StrataNumToText(points[i].Fraction);
  end;
end;

end.
