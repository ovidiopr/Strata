{ Strata: a Geant4 application for ion irradiation of layered targets.

  The crystal of one layer: structure, channeling axis, orientation and the
  profile of displaced atoms. The dialog is made in code, like the other
  small dialogs of the window. }
unit uCrystalDlg;

{$mode objfpc}{$H+}

interface

uses
  uStrataConfig;

const
  // The crystals the engine has built in
  kStrataCrystals: array[0..4] of String = ('Si', 'Ge', 'C', 'W', 'quartz');

// Edits the crystal of layer AIndex, false if cancelled; once initialized only tilt and defects change
function EditLayerCrystal(var ADef: TStrataLayerDef; AIndex: Integer; AInitialized: Boolean): Boolean;

// What the layer grid shows for a layer's crystal
function CrystalSummary(const ADef: TStrataLayerDef): String;

implementation

uses
  Classes, SysUtils, Forms, Controls, StdCtrls, ExtCtrls, Grids, Spin, Dialogs,
  ButtonPanel;

function CrystalSummary(const ADef: TStrataLayerDef): String;
begin
  if ADef.Crystal = '' then Exit('');
  Result := Format('%s [%d %d %d]', [ADef.Crystal, ADef.Axis[0], ADef.Axis[1], ADef.Axis[2]]);
  if ADef.Tilt <> 0 then
    Result := Result + Format(', tilt %s deg', [StrataNumToText(ADef.Tilt)]);
  if Length(ADef.Defects) > 0 then
    Result := Result + ', damaged';
end;

type
  // Event handlers of the dialog's buttons
  TCrystalDlgHandler = class
    Grid: TStringGrid;
    procedure AddRow(Sender: TObject);
    procedure RemoveRow(Sender: TObject);
    procedure LoadFile(Sender: TObject);
  end;

procedure TCrystalDlgHandler.AddRow(Sender: TObject);
begin
  Grid.RowCount := Grid.RowCount + 1;
  Grid.Row := Grid.RowCount - 1;
end;

procedure TCrystalDlgHandler.RemoveRow(Sender: TObject);
begin
  if Grid.Row >= Grid.FixedRows then Grid.DeleteRow(Grid.Row);
end;

procedure TCrystalDlgHandler.LoadFile(Sender: TObject);
var
  open: TOpenDialog;
  points: TStrataDefectPoints;
  error: String;
  i: Integer;
begin
  open := TOpenDialog.Create(nil);
  try
    open.Title := 'Profile of displaced atoms';
    open.Filter := 'Text files (*.txt;*.dat;*.csv)|*.txt;*.dat;*.csv|All files|*';
    if not open.Execute then Exit;
    if not StrataReadDefectFile(open.FileName, points, error) then
    begin
      MessageDlg('Strata', error, mtError, [mbOK], 0);
      Exit;
    end;
    Grid.RowCount := Length(points) + 1;
    for i := 0 to High(points) do
    begin
      Grid.Cells[0, i + 1] := StrataNumToText(points[i].Depth);
      Grid.Cells[1, i + 1] := StrataNumToText(points[i].Fraction);
    end;
  finally
    open.Free;
  end;
end;

function EditLayerCrystal(var ADef: TStrataLayerDef; AIndex: Integer; AInitialized: Boolean): Boolean;
var
  dlg: TForm;
  top, bottom: TPanel;
  info, lblCrystal, lblAxis, lblTilt, lblAzimuth, lblDefects: TLabel;
  cbCrystal: TComboBox;
  seAxis: array[0..2] of TSpinEdit;
  fseTilt, fseAzimuth: TFloatSpinEdit;
  grid: TStringGrid;
  btnAdd, btnRemove, btnLoad: TButton;
  buttons: TButtonPanel;
  handler: TCrystalDlgHandler;
  i, k, bad: Integer;
  depth, fraction: Double;
  name: String;
  points: TStrataDefectPoints;

  // A label and its control on one row of the top panel
  procedure Place(ALabel: TLabel; AControl: TControl; ARow: Integer; const ACaption: String);
  begin
    ALabel.Parent := top;
    ALabel.Caption := ACaption;
    ALabel.Left := 8;
    ALabel.Top := 12 + 30*ARow;
    AControl.Parent := top;
    AControl.Left := 160;
    AControl.Top := 8 + 30*ARow;
  end;

begin
  Result := False;
  dlg := TForm.CreateNew(nil);
  handler := TCrystalDlgHandler.Create;
  try
    dlg.Caption := Format('Crystal of layer %d', [AIndex]);
    dlg.Position := poScreenCenter;
    dlg.Width := 460;
    dlg.Height := 520;

    info := TLabel.Create(dlg);
    info.Parent := dlg;
    info.Align := alTop;
    info.BorderSpacing.Around := 8;
    info.WordWrap := True;
    if AInitialized then
      info.Caption := 'The engine is initialised: a change of crystal or axis needs a new '
        + 'initialisation; the orientation and the displaced atoms apply from the next run.'
    else
      info.Caption := 'Light ions near the axis are followed in the crystal''s potential. '
        + 'Give the layer the crystal''s material and density.';

    top := TPanel.Create(dlg);
    top.Parent := dlg;
    top.Align := alTop;
    top.Height := 128;
    top.BevelOuter := bvNone;

    lblCrystal := TLabel.Create(dlg);
    cbCrystal := TComboBox.Create(dlg);
    cbCrystal.Style := csDropDownList;
    cbCrystal.Width := 140;
    cbCrystal.Items.Add('none (amorphous)');
    for name in kStrataCrystals do cbCrystal.Items.Add(name);
    cbCrystal.ItemIndex := 0;
    for i := 0 to High(kStrataCrystals) do
      if kStrataCrystals[i] = ADef.Crystal then cbCrystal.ItemIndex := i + 1;
    Place(lblCrystal, cbCrystal, 0, 'Crystal');

    lblAxis := TLabel.Create(dlg);
    for k := 0 to 2 do
    begin
      seAxis[k] := TSpinEdit.Create(dlg);
      seAxis[k].MinValue := -9;
      seAxis[k].MaxValue := 9;
      seAxis[k].Width := 56;
      seAxis[k].Value := ADef.Axis[k];
    end;
    Place(lblAxis, seAxis[0], 1, 'Axis [u v w]');
    for k := 1 to 2 do
    begin
      seAxis[k].Parent := top;
      seAxis[k].Top := seAxis[0].Top;
      seAxis[k].Left := seAxis[0].Left + 62*k;
    end;

    lblTilt := TLabel.Create(dlg);
    fseTilt := TFloatSpinEdit.Create(dlg);
    fseTilt.DecimalPlaces := 3;
    fseTilt.MinValue := 0;
    fseTilt.MaxValue := 90;
    fseTilt.Increment := 0.1;
    fseTilt.Width := 100;
    fseTilt.Value := ADef.Tilt;
    Place(lblTilt, fseTilt, 2, 'Tilt from normal (deg)');

    lblAzimuth := TLabel.Create(dlg);
    fseAzimuth := TFloatSpinEdit.Create(dlg);
    fseAzimuth.DecimalPlaces := 3;
    fseAzimuth.MinValue := -360;
    fseAzimuth.MaxValue := 360;
    fseAzimuth.Increment := 1;
    fseAzimuth.Width := 100;
    fseAzimuth.Value := ADef.Azimuth;
    Place(lblAzimuth, fseAzimuth, 3, 'Azimuth of tilt (deg)');

    lblDefects := TLabel.Create(dlg);
    lblDefects.Parent := dlg;
    lblDefects.Align := alTop;
    lblDefects.BorderSpacing.Around := 8;
    lblDefects.WordWrap := True;
    lblDefects.Caption := 'Displaced atoms: fraction of the crystal''s atoms displaced at random, '
      + 'against depth from the layer''s front (linear between points, constant beyond). '
      + 'One point makes it uniform; none, a perfect crystal.';

    buttons := TButtonPanel.Create(dlg);
    buttons.Parent := dlg;
    buttons.ShowButtons := [pbOK, pbCancel];

    bottom := TPanel.Create(dlg);
    bottom.Parent := dlg;
    bottom.Align := alBottom;
    bottom.Height := 36;
    bottom.BevelOuter := bvNone;
    btnAdd := TButton.Create(dlg);
    btnAdd.Parent := bottom;
    btnAdd.Caption := 'Add point';
    btnAdd.Left := 8;
    btnAdd.Top := 4;
    btnAdd.Width := 110;
    btnRemove := TButton.Create(dlg);
    btnRemove.Parent := bottom;
    btnRemove.Caption := 'Remove point';
    btnRemove.Left := 124;
    btnRemove.Top := 4;
    btnRemove.Width := 110;
    btnLoad := TButton.Create(dlg);
    btnLoad.Parent := bottom;
    btnLoad.Caption := 'Load file...';
    btnLoad.Left := 240;
    btnLoad.Top := 4;
    btnLoad.Width := 110;

    grid := TStringGrid.Create(dlg);
    grid.Parent := dlg;
    grid.Align := alClient;
    grid.BorderSpacing.Around := 8;
    grid.FixedCols := 0;
    grid.ColCount := 2;
    grid.RowCount := Length(ADef.Defects) + 1;
    grid.Options := grid.Options + [goEditing, goColSizing];
    grid.Cells[0, 0] := 'Depth (nm)';
    grid.Cells[1, 0] := 'Fraction';
    grid.ColWidths[0] := 140;
    grid.ColWidths[1] := 140;
    for i := 0 to High(ADef.Defects) do
    begin
      grid.Cells[0, i + 1] := StrataNumToText(ADef.Defects[i].Depth);
      grid.Cells[1, i + 1] := StrataNumToText(ADef.Defects[i].Fraction);
    end;

    handler.Grid := grid;
    btnAdd.OnClick := @handler.AddRow;
    btnRemove.OnClick := @handler.RemoveRow;
    btnLoad.OnClick := @handler.LoadFile;

    while dlg.ShowModal = mrOK do
    begin
      if (cbCrystal.ItemIndex > 0) and (seAxis[0].Value = 0) and (seAxis[1].Value = 0)
         and (seAxis[2].Value = 0) then
      begin
        MessageDlg('Strata', 'The axis [0 0 0] has no direction.', mtError, [mbOK], 0);
        Continue;
      end;
      // Rows left empty are ignored; anything else has to be a valid point
      SetLength(points, 0);
      bad := 0;
      for i := 1 to grid.RowCount - 1 do
      begin
        if (Trim(grid.Cells[0, i]) = '') and (Trim(grid.Cells[1, i]) = '') then Continue;
        depth := StrataTextToNum(grid.Cells[0, i], -1);
        fraction := StrataTextToNum(grid.Cells[1, i], -1);
        if (depth < 0) or (fraction < 0) or (fraction > 1) then
        begin
          bad := i;
          Break;
        end;
        k := Length(points);
        SetLength(points, k + 1);
        points[k].Depth := depth;
        points[k].Fraction := fraction;
      end;
      if bad > 0 then
      begin
        MessageDlg('Strata', Format('Row %d: the depth must be positive and the fraction '
                   + 'between 0 and 1.', [bad]), mtError, [mbOK], 0);
        Continue;
      end;
      ADef.Defects := points;
      if cbCrystal.ItemIndex > 0 then
        ADef.Crystal := kStrataCrystals[cbCrystal.ItemIndex - 1]
      else
        ADef.Crystal := '';
      for k := 0 to 2 do ADef.Axis[k] := seAxis[k].Value;
      ADef.Tilt := fseTilt.Value;
      ADef.Azimuth := fseAzimuth.Value;
      Result := True;
      Break;
    end;
  finally
    handler.Free;
    dlg.Free;
  end;
end;

end.
