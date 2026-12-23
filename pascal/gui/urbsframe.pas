{==============================================================================
  uRBSFrame.pas: the RBS tab -- the backscattering detector, its cross-section
  tables, and the simulated spectrum with its partial spectra beside a
  measured one.
==============================================================================}

unit uRBSFrame;

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Math, Forms, Controls, ExtCtrls, StdCtrls, Grids, Spin,
  CheckLst, Dialogs, Graphics, TAGraph, TASeries, uSciEdit,
  uStrataApi, uStrataEngine, uStrataConfig, uStrataWidgets, uKeptSeries;

type
  TDoubleArray = array of Double;

  { TRBSFrame }

  // Beam particle, ion Z and A, energy in keV and the Z of every element in the layers
  TRBSSetupQuery = function(out AParticle: String; out AIonZ, AIonA: Integer;
    out AEnergy: Double; AElements: TStrings): Boolean of object;

  TRBSFrame = class(TFrame)
    sbRBSSettings: TScrollBox;
    chkRBS: TCheckBox;
    gbRBSDetector: TGroupBox;
    lblRBSAngle: TLabel;
    seRBSAngle: TSciEdit;
    lblRBSGeometry: TLabel;
    cbRBSGeometry: TComboBox;
    chkRBSTiltFollows: TCheckBox;
    lblRBSTiltSpacer: TLabel;
    lblRBSTilt: TLabel;
    seRBSTilt: TSciEdit;
    lblRBSSolidAngle: TLabel;
    seRBSSolidAngle: TSciEdit;
    lblRBSResolution: TLabel;
    seRBSResolution: TSciEdit;
    lblRBSSlope: TLabel;
    fseRBSSlope: TFloatSpinEdit;
    lblRBSDeadMaterial: TLabel;
    cbRBSDeadMaterial: TComboBox;
    lblRBSDeadThickness: TLabel;
    seRBSDeadThickness: TSciEdit;
    chkRBSScreening: TCheckBox;
    chkRBSStraggling: TCheckBox;
    chkRBSIsotopes: TCheckBox;
    lblRBSSpacer: TLabel;
    gbRBSTables: TGroupBox;
    sgRBSTables: TStringGrid;
    pnlRBSTableButtons: TPanel;
    btnRBSAddTable: TButton;
    btnRBSRemoveTable: TButton;
    btnRBSSuggest: TButton;
    gbRBSCompare: TGroupBox;
    btnRBSMeasured: TButton;
    edRBSMeasured: TEdit;
    lblRBSColumn: TLabel;
    cbRBSColumn: TComboBox;
    lblRBSOffset: TLabel;
    seRBSOffset: TSciEdit;
    lblRBSGain: TLabel;
    seRBSGain: TSciEdit;
    lblRBSCharge: TLabel;
    seRBSCharge: TSciEdit;
    lblRBSChargeState: TLabel;
    spRBSChargeState: TSpinEdit;
    lblRBSIons: TLabel;
    lblRBSIonsValue: TLabel;
    lblRBSFrom: TLabel;
    spRBSFrom: TSpinEdit;
    lblRBSTo: TLabel;
    spRBSTo: TSpinEdit;
    btnRBSFit: TButton;
    lblRBSChi2: TLabel;
    spltRBS: TSplitter;
    pnlRBSPlot: TPanel;
    pnlRBSPlotTop: TPanel;
    lblRBSAxis: TLabel;
    cbRBSAxis: TComboBox;
    btnRBSRefresh: TButton;
    btnRBSKeep: TButton;
    btnRBSClearKept: TButton;
    clbRBSPartials: TCheckListBox;
    chtRBS: TChart;
    lsRBSTotal: TLineSeries;
    lsRBSMeasured: TLineSeries;
    odRBSTable: TOpenDialog;
    odRBSMeasured: TOpenDialog;
    procedure chkRBSChange(Sender: TObject);
    procedure chkRBSTiltFollowsChange(Sender: TObject);
    procedure btnRBSAddTableClick(Sender: TObject);
    procedure btnRBSRemoveTableClick(Sender: TObject);
    procedure btnRBSSuggestClick(Sender: TObject);
    procedure btnRBSMeasuredClick(Sender: TObject);
    procedure btnRBSFitClick(Sender: TObject);
    procedure btnRBSRefreshClick(Sender: TObject);
    procedure btnRBSKeepClick(Sender: TObject);
    procedure btnRBSClearKeptClick(Sender: TObject);
    procedure ComparisonChange(Sender: TObject);
    procedure clbRBSPartialsClickCheck(Sender: TObject);
  private
    FEngine: TStrataEngine;
    FRunning: Boolean;
    FOnEnabledChange: TNotifyEvent;
    FOnSetupQuery: TRBSSetupQuery;
    // The measured file: channel numbers and its data columns
    FMeasChannel: array of Double;
    FMeasColumns: array of array of Double;
    // The simulation as last read: bin edges in keV, counts per ion per bin
    FSimLo, FSimHi: array of Double;
    FSimTotal: array of Double;
    FSimParts: array of array of Double;
    // h1[80] as described while the engine was idle; asking during a run would wait for its end
    FH1Info: TStrataHistogram;
    FH1InfoValid: Boolean;
    FPartNames: TStringList;
    FHidden: TStringList;
    FPartSeries: array of TLineSeries;
    // Kept copies of h1[80], read while the engine is idle, with their own bin edges in keV
    FKept: TStrataKeptHistograms;
    FKeptLo, FKeptHi: array of TDoubleArray;
    FKeptSeries: TKeptSeries;
    // How Redraw is drawing, for FillKept
    FDrawByChannel: Boolean;
    FDrawScale: Double;
    FDrawC0, FDrawC1: Integer;
    function CalOffset: Double;
    function CalGain: Double;
    function Ions: Double;
    function MeasuredLoaded: Boolean;
    function MeasuredCounts: TDoubleArray;
    function Rebinned(const AY: array of Double; AChannel: Integer): Double;
    function RebinnedOn(const ALo, AHi, AY: array of Double; AChannel: Integer): Double;
    procedure ReadKept;
    procedure FillKept(const ACopy: TStrataKeptHistogram; ASeries: TLineSeries);
    procedure LoadMeasured(const AFileName: String; AColumn: Integer);
    procedure ReadSimulation;
    procedure Redraw;
    procedure ShowChiSquare;
  public
    constructor Create(AOwner: TComponent); override;
    destructor Destroy; override;
    procedure SetEngine(AEngine: TStrataEngine);
    procedure UpdateState(ARunning: Boolean);
    procedure ConfigToWidgets(AConfig: TStrataConfig);
    procedure ConfigFromWidgets(AConfig: TStrataConfig);
    // Sends the detector and its tables to the engine
    procedure Apply;
    // Reads the spectra from the engine and draws them
    procedure Refresh(ARunning: Boolean);
    // Reads what h1[80] looks like, before a run starts
    procedure PrepareRun;
    procedure Clear;
    property OnEnabledChange: TNotifyEvent read FOnEnabledChange write FOnEnabledChange;
    // Asked for the beam and the elements of the layers when tables are suggested
    property OnSetupQuery: TRBSSetupQuery read FOnSetupQuery write FOnSetupQuery;
  end;

implementation

uses
  ButtonPanel, uStrataIbandl;

{$R *.lfm}

const
  kStrataH1RBSId = 80;
  kElementary = 1.602176634e-19;   // C
  colTableFile = 0;
  colTableTarget = 1;
  kPartColors: array[0..7] of TColor = (clRed, clGreen, clPurple, clTeal, clOlive,
                                        clMaroon, clFuchsia, clGray);

{ TRBSFrame }

constructor TRBSFrame.Create(AOwner: TComponent);
begin
  inherited Create(AOwner);
  FPartNames := TStringList.Create;
  FHidden := TStringList.Create;
  sgRBSTables.ColCount := 2;
  sgRBSTables.RowCount := 1;
  sgRBSTables.FixedRows := 1;
  sgRBSTables.FixedCols := 0;
  sgRBSTables.Cells[colTableFile, 0] := 'File';
  sgRBSTables.Cells[colTableTarget, 0] := 'Target';
end;

destructor TRBSFrame.Destroy;
begin
  FPartNames.Free;
  FHidden.Free;
  inherited Destroy;
end;

procedure TRBSFrame.SetEngine(AEngine: TStrataEngine);
begin
  FEngine := AEngine;
end;

procedure TRBSFrame.UpdateState(ARunning: Boolean);
var
  on_: Boolean;
begin
  FRunning := ARunning;
  on_ := chkRBS.Checked and (not ARunning);
  chkRBS.Enabled := not ARunning;
  seRBSAngle.Enabled := on_;
  cbRBSGeometry.Enabled := on_;
  chkRBSTiltFollows.Enabled := on_;
  seRBSTilt.Enabled := on_ and (not chkRBSTiltFollows.Checked);
  seRBSSolidAngle.Enabled := on_;
  seRBSResolution.Enabled := on_;
  fseRBSSlope.Enabled := on_;
  cbRBSDeadMaterial.Enabled := on_;
  seRBSDeadThickness.Enabled := on_;
  chkRBSScreening.Enabled := on_;
  chkRBSStraggling.Enabled := on_;
  chkRBSIsotopes.Enabled := on_;
  sgRBSTables.Enabled := on_;
  btnRBSAddTable.Enabled := on_;
  btnRBSRemoveTable.Enabled := on_ and (sgRBSTables.RowCount > 1);
  btnRBSSuggest.Enabled := on_;
  // The comparison works on what is already there, run or no run
  btnRBSMeasured.Enabled := True;
  edRBSMeasured.Enabled := True;
  cbRBSColumn.Enabled := MeasuredLoaded and (cbRBSColumn.Items.Count > 1);
  seRBSOffset.Enabled := True;
  seRBSGain.Enabled := True;
  seRBSCharge.Enabled := True;
  spRBSChargeState.Enabled := True;
  spRBSFrom.Enabled := MeasuredLoaded;
  spRBSTo.Enabled := MeasuredLoaded;
  btnRBSFit.Enabled := MeasuredLoaded and (cbRBSAxis.ItemIndex = 1) and (not ARunning);
  cbRBSAxis.Enabled := True;
  btnRBSRefresh.Enabled := True;
  btnRBSKeep.Enabled := not ARunning;
  btnRBSClearKept.Enabled := not ARunning;
  clbRBSPartials.Enabled := True;
end;

{ --- configuration -------------------------------------------------------- }

procedure TRBSFrame.ConfigToWidgets(AConfig: TStrataConfig);
var
  i: Integer;
  haveSpectrum: Boolean;
begin
  chkRBS.Checked := AConfig.RBSOn;
  SetQuantity(seRBSAngle, AConfig.RBSAngle, 'deg', 'deg');
  if SameText(AConfig.RBSGeometry, 'Cornell') then cbRBSGeometry.ItemIndex := 1
  else cbRBSGeometry.ItemIndex := 0;
  chkRBSTiltFollows.Checked := AConfig.RBSTiltFollowsBeam;
  SetQuantity(seRBSTilt, AConfig.RBSTilt, 'deg', 'deg');
  SetQuantity(seRBSSolidAngle, AConfig.RBSSolidAngle, AConfig.RBSSolidAngleUnit, 'msr');
  SetQuantity(seRBSResolution, AConfig.RBSResolution, AConfig.RBSResolutionUnit, 'keV');
  fseRBSSlope.Value := AConfig.RBSResolutionSlope;
  cbRBSDeadMaterial.Text := AConfig.RBSDeadMaterial;
  SetQuantity(seRBSDeadThickness, AConfig.RBSDeadThickness, AConfig.RBSDeadThicknessUnit, 'nm');
  chkRBSScreening.Checked := AConfig.RBSScreening;
  chkRBSStraggling.Checked := AConfig.RBSStraggling;
  chkRBSIsotopes.Checked := AConfig.RBSIsotopes;

  sgRBSTables.RowCount := Length(AConfig.RBSTables) + 1;
  for i := 0 to High(AConfig.RBSTables) do
  begin
    sgRBSTables.Cells[colTableFile, i + 1] := AConfig.RBSTables[i].FileName;
    sgRBSTables.Cells[colTableTarget, i + 1] := AConfig.RBSTables[i].Target;
  end;

  SetQuantity(seRBSOffset, AConfig.RBSCalOffset, 'keV', 'keV');
  SetQuantity(seRBSGain, AConfig.RBSCalGain, 'keV', 'keV');
  seRBSCharge.Text := StrataNumToText(AConfig.RBSCharge) + ' uC';
  spRBSChargeState.Value := Max(1, AConfig.RBSChargeState);
  spRBSFrom.Value := AConfig.RBSFitFrom;
  spRBSTo.Value := AConfig.RBSFitTo;
  haveSpectrum := False;
  if (AConfig.RBSMeasuredFile <> '') and FileExists(AConfig.RBSMeasuredFile) then
  try
    LoadMeasured(AConfig.RBSMeasuredFile, AConfig.RBSMeasuredColumn);
    haveSpectrum := True;
  except
    // An unreadable spectrum must not stop the configuration from loading
    on Exception do ;
  end;
  if not haveSpectrum then
  begin
    edRBSMeasured.Text := AConfig.RBSMeasuredFile;
    SetLength(FMeasChannel, 0);
    SetLength(FMeasColumns, 0);
    cbRBSColumn.Items.Clear;
  end;
  Redraw;
end;

procedure TRBSFrame.ConfigFromWidgets(AConfig: TStrataConfig);
var
  i, n: Integer;
  v: Double;
  u: String;
begin
  AConfig.RBSOn := chkRBS.Checked;
  AConfig.RBSAngle := ReadRef(seRBSAngle, sqAngle, 165);
  if cbRBSGeometry.ItemIndex = 1 then AConfig.RBSGeometry := 'Cornell'
  else AConfig.RBSGeometry := 'IBM';
  AConfig.RBSTiltFollowsBeam := chkRBSTiltFollows.Checked;
  AConfig.RBSTilt := ReadRef(seRBSTilt, sqAngle, 0);
  if ReadAsTyped(seRBSSolidAngle, sqSolidAngle, v, u) then
  begin
    AConfig.RBSSolidAngle := v;
    AConfig.RBSSolidAngleUnit := u;
  end;
  if ReadAsTyped(seRBSResolution, sqEnergy, v, u) then
  begin
    AConfig.RBSResolution := v;
    AConfig.RBSResolutionUnit := u;
  end;
  AConfig.RBSResolutionSlope := fseRBSSlope.Value;
  AConfig.RBSDeadMaterial := Trim(cbRBSDeadMaterial.Text);
  if ReadAsTyped(seRBSDeadThickness, sqLength, v, u) then
  begin
    AConfig.RBSDeadThickness := v;
    AConfig.RBSDeadThicknessUnit := u;
  end;
  if AConfig.RBSDeadThickness <= 0 then AConfig.RBSDeadMaterial := '';
  AConfig.RBSScreening := chkRBSScreening.Checked;
  AConfig.RBSStraggling := chkRBSStraggling.Checked;
  AConfig.RBSIsotopes := chkRBSIsotopes.Checked;

  n := 0;
  SetLength(AConfig.RBSTables, sgRBSTables.RowCount - 1);
  for i := 1 to sgRBSTables.RowCount - 1 do
    if Trim(sgRBSTables.Cells[colTableFile, i]) <> '' then
    begin
      AConfig.RBSTables[n].FileName := Trim(sgRBSTables.Cells[colTableFile, i]);
      AConfig.RBSTables[n].Target := Trim(sgRBSTables.Cells[colTableTarget, i]);
      Inc(n);
    end;
  SetLength(AConfig.RBSTables, n);

  AConfig.RBSMeasuredFile := edRBSMeasured.Text;
  AConfig.RBSMeasuredColumn := Max(1, cbRBSColumn.ItemIndex + 1);
  AConfig.RBSCalOffset := CalOffset;
  AConfig.RBSCalGain := CalGain;
  AConfig.RBSCharge := Ions*spRBSChargeState.Value*kElementary*1e6;
  AConfig.RBSChargeState := spRBSChargeState.Value;
  AConfig.RBSFitFrom := spRBSFrom.Value;
  AConfig.RBSFitTo := spRBSTo.Value;
end;

{ --- the engine ------------------------------------------------------------- }

procedure TRBSFrame.Apply;
var
  i: Integer;
  thickness: Double;
begin
  if (FEngine = nil) or (not FEngine.IsOpen) then Exit;
  FEngine.ApplyFmt('/strata/rbs/enable %s', [G4Bool(chkRBS.Checked)]);
  if not chkRBS.Checked then Exit;
  FEngine.ApplyFmt('/strata/rbs/angle %s deg', [NumToG4(ReadRef(seRBSAngle, sqAngle, 165))]);
  if cbRBSGeometry.ItemIndex = 1 then FEngine.Apply('/strata/rbs/geometry Cornell')
  else FEngine.Apply('/strata/rbs/geometry IBM');
  if chkRBSTiltFollows.Checked then
    FEngine.Apply('/strata/rbs/followBeam true')
  else
    FEngine.ApplyFmt('/strata/rbs/tilt %s deg', [NumToG4(ReadRef(seRBSTilt, sqAngle, 0))]);
  FEngine.ApplyFmt('/strata/rbs/solidAngle %s msr',
                   [NumToG4(ReadRef(seRBSSolidAngle, sqSolidAngle, 1))]);
  FEngine.ApplyFmt('/strata/rbs/resolution %s MeV',
                   [NumToG4(ReadRef(seRBSResolution, sqEnergy, 0))]);
  FEngine.ApplyFmt('/strata/rbs/resolutionSlope %s', [NumToG4(fseRBSSlope.Value)]);
  thickness := ReadRef(seRBSDeadThickness, sqLength, 0);
  if (Trim(cbRBSDeadMaterial.Text) <> '') and (thickness > 0) then
    FEngine.ApplyFmt('/strata/rbs/deadLayer %s %s mm',
                     [Trim(cbRBSDeadMaterial.Text), NumToG4(thickness)])
  else
    FEngine.Apply('/strata/rbs/deadLayer G4_Galactic 0 mm');
  FEngine.ApplyFmt('/strata/rbs/screening %s', [G4Bool(chkRBSScreening.Checked)]);
  FEngine.ApplyFmt('/strata/rbs/straggling %s', [G4Bool(chkRBSStraggling.Checked)]);
  FEngine.ApplyFmt('/strata/rbs/isotopes %s', [G4Bool(chkRBSIsotopes.Checked)]);
  FEngine.Apply(Trim('/strata/rbs/crossSection/ibandl ' + StrataQuotedPath(StrataIbandlUserFolder)));
  FEngine.Apply('/strata/rbs/crossSection/clear');
  for i := 1 to sgRBSTables.RowCount - 1 do
    if Trim(sgRBSTables.Cells[colTableFile, i]) <> '' then
      FEngine.Apply(Trim('/strata/rbs/crossSection/load '
                         + StrataQuotedPath(Trim(sgRBSTables.Cells[colTableFile, i])) + ' '
                         + Trim(sgRBSTables.Cells[colTableTarget, i])));
end;

{ --- the tables ------------------------------------------------------------- }

// The tilt box is only for a sample tilted against the beam
procedure TRBSFrame.chkRBSTiltFollowsChange(Sender: TObject);
begin
  UpdateState(FRunning);
end;

procedure TRBSFrame.chkRBSChange(Sender: TObject);
begin
  if Assigned(FOnEnabledChange) then FOnEnabledChange(Self);
end;

procedure TRBSFrame.btnRBSAddTableClick(Sender: TObject);
var
  i: Integer;
begin
  if not odRBSTable.Execute then Exit;
  for i := 0 to odRBSTable.Files.Count - 1 do
  begin
    sgRBSTables.RowCount := sgRBSTables.RowCount + 1;
    sgRBSTables.Cells[colTableFile, sgRBSTables.RowCount - 1] := odRBSTable.Files[i];
    sgRBSTables.Cells[colTableTarget, sgRBSTables.RowCount - 1] := '';
  end;
  UpdateState(FRunning);
end;

procedure TRBSFrame.btnRBSRemoveTableClick(Sender: TObject);
begin
  if sgRBSTables.Row < 1 then Exit;
  sgRBSTables.DeleteRow(sgRBSTables.Row);
  UpdateState(FRunning);
end;

// Lists the IBANDL tables for the beam and the sample, the best one for each isotope ticked
procedure TRBSFrame.btnRBSSuggestClick(Sender: TObject);
const
  colUse = 0; colTarget = 1; colAngle = 2; colRange = 3; colCovers = 4; colPoints = 5;
  colUnits = 6; colSource = 7; colFile = 8;
  kTitles: array[0..8] of String = ('Use', 'Target', 'Angle (deg)', 'Energy (keV)',
    'Covers the beam', 'Points', 'Units', 'Source', 'File');
var
  particle, folder, f: String;
  ionZ, ionA, z1, a1, i, k, r: Integer;
  energy, theta: Double;
  elements: TStringList;
  zs: array of Integer;
  tables: TStrataIbandlTables;
  cands: TStrataIbandlCandidates;
  chosen: array of Integer;
  dlg: TForm;
  info: TLabel;
  grid: TStringGrid;
  buttons: TButtonPanel;
  col: TGridColumn;
  t: TStrataIbandlTable;
  same: Boolean;
begin
  // The engine sits beside the library the window loaded, and the tables beside the engine
  folder := StrataIbandlFolder([ExtractFilePath(StrataLibraryPath), ExtractFilePath(ParamStr(0)),
                                ExtractFilePath(GetEnvironmentVariable('STRATA_ENGINE'))]);
  if (folder = '') or not StrataLoadIbandlIndex(folder, tables) then
  begin
    MessageDlg('Strata', 'The IBANDL tables were not found beside the Strata library ('
               + ExtractFilePath(StrataLibraryPath) + ') or the window. They are installed '
               + 'with Strata, and a build copies them to its build folder; the environment '
               + 'variable STRATA_IBANDL can point to them.', mtError, [mbOK], 0);
    Exit;
  end;

  elements := TStringList.Create;
  try
    if not (Assigned(FOnSetupQuery) and FOnSetupQuery(particle, ionZ, ionA, energy, elements)) then
    begin
      MessageDlg('Strata', 'Start the engine first: it tells which elements the layers contain.',
                 mtInformation, [mbOK], 0);
      Exit;
    end;
    if not StrataIbandlProjectile(particle, ionZ, ionA, z1, a1) then
    begin
      MessageDlg('Strata', 'IBANDL has no elastic-scattering tables for a ' + particle + ' beam.',
                 mtInformation, [mbOK], 0);
      Exit;
    end;
    SetLength(zs, elements.Count);
    for i := 0 to elements.Count - 1 do zs[i] := StrToIntDef(elements[i], 0);
  finally
    elements.Free;
  end;

  theta := ReadRef(seRBSAngle, sqAngle, 165);
  cands := StrataIbandlCandidates(tables, z1, a1, zs, energy, theta);
  if Length(cands) = 0 then
  begin
    MessageDlg('Strata', 'IBANDL has no table for this beam on the elements of the layers.',
               mtInformation, [mbOK], 0);
    Exit;
  end;

  dlg := TForm.CreateNew(nil);
  try
    dlg.Caption := 'Cross-sections from IBANDL';
    dlg.Position := poScreenCenter;
    dlg.Width := 980;
    dlg.Height := 480;
    info := TLabel.Create(dlg);
    info.Parent := dlg;
    info.Align := alTop;
    info.BorderSpacing.Around := 8;
    info.WordWrap := True;
    info.Caption := Format('%s, %s keV, detector at %s deg. Ticked: for each isotope, the table '
      + 'closest in angle, within %s deg, that covers the beam energy. A table for the natural '
      + 'element is only ticked when no isotope of it has one.',
      [particle, StrataNumToText(energy), StrataNumToText(theta), StrataNumToText(kStrataIbandlMaxAngle)]);
    buttons := TButtonPanel.Create(dlg);
    buttons.Parent := dlg;
    buttons.ShowButtons := [pbOK, pbCancel];
    grid := TStringGrid.Create(dlg);
    grid.Parent := dlg;
    grid.Align := alClient;
    grid.BorderSpacing.Around := 8;
    grid.FixedCols := 0;
    grid.Options := grid.Options + [goEditing, goColSizing];
    for k := 0 to High(kTitles) do
    begin
      col := grid.Columns.Add;
      col.Title.Caption := kTitles[k];
      col.ReadOnly := k <> colUse;
      if k = colUse then col.ButtonStyle := cbsCheckboxColumn;
    end;
    grid.RowCount := Length(cands) + 1;
    for i := 0 to High(cands) do
    begin
      t := tables[cands[i].Index];
      r := i + 1;
      if cands[i].Suggested then grid.Cells[colUse, r] := '1' else grid.Cells[colUse, r] := '0';
      grid.Cells[colTarget, r] := StrataIbandlTargetName(t);
      grid.Cells[colAngle, r] := StrataNumToText(t.Theta);
      grid.Cells[colRange, r] := StrataNumToText(t.EMin) + ' - ' + StrataNumToText(t.EMax);
      if cands[i].Covers then grid.Cells[colCovers, r] := 'yes' else grid.Cells[colCovers, r] := 'no';
      grid.Cells[colPoints, r] := IntToStr(t.Points);
      grid.Cells[colUnits, r] := t.Units;
      grid.Cells[colSource, r] := t.Source;
      grid.Cells[colFile, r] := t.Path;
    end;
    grid.AutoSizeColumns;
    if grid.Columns[colSource].Width > 320 then grid.Columns[colSource].Width := 320;
    if dlg.ShowModal <> mrOK then Exit;

    chosen := nil;
    for i := 0 to High(cands) do
      if grid.Cells[colUse, i + 1] = '1' then
      begin
        SetLength(chosen, Length(chosen) + 1);
        chosen[High(chosen)] := cands[i].Index;
      end;
  finally
    dlg.Free;
  end;
  if Length(chosen) = 0 then Exit;

  // An earlier IBANDL table for the same target gives way
  for r := sgRBSTables.RowCount - 1 downto 1 do
  begin
    f := Trim(sgRBSTables.Cells[colTableFile, r]);
    if Copy(f, 1, Length(kStrataIbandlPrefix)) <> kStrataIbandlPrefix then Continue;
    Delete(f, 1, Length(kStrataIbandlPrefix));
    same := False;
    for i := 0 to High(tables) do
      if tables[i].Path = f then
        for k := 0 to High(chosen) do
          if (tables[chosen[k]].Z1 = tables[i].Z1) and (tables[chosen[k]].A1 = tables[i].A1)
             and (tables[chosen[k]].Z2 = tables[i].Z2) and (tables[chosen[k]].A2 = tables[i].A2) then
            same := True;
    if same then sgRBSTables.DeleteRow(r);
  end;
  for k := 0 to High(chosen) do
  begin
    sgRBSTables.RowCount := sgRBSTables.RowCount + 1;
    sgRBSTables.Cells[colTableFile, sgRBSTables.RowCount - 1] := kStrataIbandlPrefix + tables[chosen[k]].Path;
    sgRBSTables.Cells[colTableTarget, sgRBSTables.RowCount - 1] := '';
  end;
  UpdateState(FRunning);
end;

{ --- the measured spectrum ------------------------------------------------ }

function TRBSFrame.MeasuredLoaded: Boolean;
begin
  Result := (Length(FMeasChannel) > 0) and (Length(FMeasColumns) > 0);
end;

// Columns separated by blanks, tabs, commas or semicolons; a first line of words names them
procedure TRBSFrame.LoadMeasured(const AFileName: String; AColumn: Integer);
var
  lines, words, names: TStringList;
  i, k, n, first: Integer;
  text_: String;
  v: Double;
  rows: array of array of Double;
  ok: Boolean;
  fs: TFormatSettings;
begin
  fs := DefaultFormatSettings;
  fs.DecimalSeparator := '.';
  lines := TStringList.Create;
  words := TStringList.Create;
  names := TStringList.Create;
  try
    lines.LoadFromFile(AFileName);
    n := 0;
    rows := nil;
    for i := 0 to lines.Count - 1 do
    begin
      text_ := StringReplace(lines[i], #9, ' ', [rfReplaceAll]);
      text_ := StringReplace(text_, ',', ' ', [rfReplaceAll]);
      text_ := StringReplace(text_, ';', ' ', [rfReplaceAll]);
      words.Clear;
      ExtractStrings([' '], [], PChar(text_), words);
      if words.Count = 0 then Continue;
      ok := True;
      for k := 0 to words.Count - 1 do
        if not TryStrToFloat(words[k], v, fs) then ok := False;
      if not ok then
      begin
        if (n = 0) and (names.Count = 0) then names.Assign(words);
        Continue;
      end;
      if (n > 0) and (words.Count <> Length(rows[0])) then Continue;
      SetLength(rows, n + 1);
      SetLength(rows[n], words.Count);
      for k := 0 to words.Count - 1 do rows[n][k] := StrToFloat(words[k], fs);
      Inc(n);
    end;
    if n = 0 then
      raise Exception.Create('no numbers in ' + AFileName);

    // One column is counts by channel; more are a channel and the counts beside it
    first := Ord(Length(rows[0]) > 1);
    SetLength(FMeasChannel, n);
    SetLength(FMeasColumns, Length(rows[0]) - first);
    for k := 0 to High(FMeasColumns) do SetLength(FMeasColumns[k], n);
    for i := 0 to n - 1 do
    begin
      if first = 1 then FMeasChannel[i] := rows[i][0] else FMeasChannel[i] := i;
      for k := 0 to High(FMeasColumns) do FMeasColumns[k][i] := rows[i][k + first];
    end;

    cbRBSColumn.Items.Clear;
    for k := 0 to High(FMeasColumns) do
      if (names.Count = Length(rows[0])) then cbRBSColumn.Items.Add(names[k + first])
      else cbRBSColumn.Items.Add('column ' + IntToStr(k + first + 1));
    cbRBSColumn.ItemIndex := EnsureRange(AColumn - 1, 0, cbRBSColumn.Items.Count - 1);
    edRBSMeasured.Text := AFileName;
    if spRBSTo.Value <= spRBSFrom.Value then
    begin
      spRBSFrom.Value := Round(FMeasChannel[0]);
      spRBSTo.Value := Round(FMeasChannel[n - 1]);
    end;
    cbRBSAxis.ItemIndex := 1;
  finally
    lines.Free;
    words.Free;
    names.Free;
  end;
end;

function TRBSFrame.MeasuredCounts: TDoubleArray;
var
  k: Integer;
begin
  Result := nil;
  if not MeasuredLoaded then Exit;
  k := EnsureRange(cbRBSColumn.ItemIndex, 0, High(FMeasColumns));
  Result := Copy(FMeasColumns[k], 0, Length(FMeasColumns[k]));
end;

procedure TRBSFrame.btnRBSMeasuredClick(Sender: TObject);
begin
  if not odRBSMeasured.Execute then Exit;
  try
    LoadMeasured(odRBSMeasured.FileName, 1);
  except
    on E: Exception do
      MessageDlg('Strata', 'The spectrum could not be read:' + LineEnding + E.Message,
                 mtError, [mbOK], 0);
  end;
  UpdateState(FRunning);
  Redraw;
end;

procedure TRBSFrame.ComparisonChange(Sender: TObject);
begin
  UpdateState(FRunning);
  Redraw;
end;

procedure TRBSFrame.clbRBSPartialsClickCheck(Sender: TObject);
var
  i, k: Integer;
begin
  FHidden.Clear;
  for i := 0 to clbRBSPartials.Items.Count - 1 do
    if not clbRBSPartials.Checked[i] then FHidden.Add(clbRBSPartials.Items[i]);
  for i := 0 to High(FPartSeries) do
  begin
    k := clbRBSPartials.Items.IndexOf(FPartSeries[i].Title);
    FPartSeries[i].Active := (k >= 0) and clbRBSPartials.Checked[k];
  end;
  if clbRBSPartials.Items.Count > 0 then lsRBSTotal.Active := clbRBSPartials.Checked[0];
end;

{ --- calibration and normalisation ------------------------------------------ }

function TRBSFrame.CalOffset: Double;
begin
  Result := ReadRef(seRBSOffset, sqEnergy, 0)*1000;
end;

function TRBSFrame.CalGain: Double;
begin
  Result := ReadRef(seRBSGain, sqEnergy, 0.001)*1000;
end;

// Incident ions: the collected charge over the charge each ion carries
function TRBSFrame.Ions: Double;
var
  q: Double;
begin
  Result := 0;
  if not (seRBSCharge.HasValue and (seRBSCharge.State = sesValid)) then Exit;
  try
    q := seRBSCharge.ValueAs['C'];
  except
    on ESciEditError do Exit;
  end;
  Result := q/(Max(1, spRBSChargeState.Value)*kElementary);
end;

{ --- the spectra ------------------------------------------------------------ }

procedure TRBSFrame.ReadSimulation;
var
  h, p: TStrataHistogram;
  i, k, n: Integer;
  toKeV, c, w: Double;
  part: TStrataRBSPartial;

  function Edge(AX: Double): Double;
  begin
    if h.LogX then Result := Power(10, AX)*toKeV else Result := AX*toKeV;
  end;

begin
  SetLength(FSimLo, 0);
  SetLength(FSimHi, 0);
  SetLength(FSimTotal, 0);
  SetLength(FSimParts, 0);
  FPartNames.Clear;
  if (FEngine = nil) or (not FEngine.IsOpen) then Exit;

  // During a run only the live copies can be read without waiting for the run to end
  if FRunning then
  begin
    if not FH1InfoValid then Exit;
    h := FH1Info;
    if (not h.Active) or (h.NBins <= 0) then Exit;
    if not FEngine.LiveHistogram(kStrataH1RBSId, h) then Exit;
  end
  else
  begin
    ReadKept;
    h := FEngine.Histogram(kStrataH1RBSId, True);
    FH1Info := h;
    FH1InfoValid := True;
    if (not h.Active) or (h.NBins <= 0) then Exit;
  end;
  n := Length(h.Y);
  if n = 0 then Exit;

  // The axis unit in keV, and each bin's edges
  toKeV := h.Unit_*1000;
  w := h.Width;
  SetLength(FSimLo, n);
  SetLength(FSimHi, n);
  SetLength(FSimTotal, n);
  for i := 0 to n - 1 do
  begin
    c := h.X[i];
    FSimLo[i] := Edge(c - 0.5*w);
    FSimHi[i] := Edge(c + 0.5*w);
    FSimTotal[i] := h.Y[i];
  end;

  // The partial spectra share the binning of h1[80]
  SetLength(FSimParts, FEngine.RBSPartialCount);
  for k := 0 to High(FSimParts) do
  begin
    part := FEngine.RBSPartial(k);
    FPartNames.Add(Format('L%d %s', [part.Layer, part.Element]));
    p := Default(TStrataHistogram);
    p.NBins := n;
    SetLength(FSimParts[k], n);
    if FEngine.RBSPartialSpectrum(k, p) then
      for i := 0 to Min(n, Length(p.Y)) - 1 do FSimParts[k][i] := p.Y[i];
  end;
end;

// Counts per ion that fall in one detector channel, from bins spread evenly in energy
function TRBSFrame.Rebinned(const AY: array of Double; AChannel: Integer): Double;
begin
  Result := RebinnedOn(FSimLo, FSimHi, AY, AChannel);
end;

// The same, for bins with the edges given
function TRBSFrame.RebinnedOn(const ALo, AHi, AY: array of Double; AChannel: Integer): Double;
var
  lo, hi, a, b: Double;
  i: Integer;
begin
  Result := 0;
  lo := CalOffset + CalGain*AChannel;
  hi := lo + CalGain;
  for i := 0 to Min(High(AY), Min(High(ALo), High(AHi))) do
  begin
    if (AHi[i] <= lo) or (ALo[i] >= hi) or (AHi[i] <= ALo[i]) then Continue;
    a := Max(lo, ALo[i]);
    b := Min(hi, AHi[i]);
    Result := Result + AY[i]*(b - a)/(AHi[i] - ALo[i]);
  end;
end;

// The kept copies of h1[80], each with bin edges in keV from its own centres and unit
procedure TRBSFrame.ReadKept;
var
  k, i, n: Integer;
  toKeV, w, c: Double;
begin
  if (FEngine = nil) or (not FEngine.IsOpen) then
  begin
    FKept := nil;
    Exit;
  end;
  FKept := KeptOf(FEngine.KeptHistograms, kStrataH1RBSId);
  SetLength(FKeptLo, Length(FKept));
  SetLength(FKeptHi, Length(FKept));
  for k := 0 to High(FKept) do
  begin
    case FKept[k].XUnit of
      'eV':  toKeV := 1e-3;
      'MeV': toKeV := 1e3;
      'GeV': toKeV := 1e6;
    else
      toKeV := 1;
    end;
    n := Length(FKept[k].X);
    w := 0;
    if n > 1 then w := FKept[k].X[1] - FKept[k].X[0];
    SetLength(FKeptLo[k], n);
    SetLength(FKeptHi[k], n);
    for i := 0 to n - 1 do
    begin
      c := FKept[k].X[i];
      if FKept[k].LogX then
      begin
        FKeptLo[k][i] := Power(10, c - 0.5*w)*toKeV;
        FKeptHi[k][i] := Power(10, c + 0.5*w)*toKeV;
      end
      else
      begin
        FKeptLo[k][i] := (c - 0.5*w)*toKeV;
        FKeptHi[k][i] := (c + 0.5*w)*toKeV;
      end;
    end;
  end;
end;

// One kept copy, on the axis Redraw is drawing
procedure TRBSFrame.FillKept(const ACopy: TStrataKeptHistogram; ASeries: TLineSeries);
var
  k, j, ch: Integer;
begin
  k := -1;
  for j := 0 to High(FKept) do
    if FKept[j].Index = ACopy.Index then k := j;
  if (k < 0) or (k > High(FKeptLo)) then Exit;
  if FDrawByChannel then
    for ch := FDrawC0 to FDrawC1 do
      ASeries.AddXY(ch, FDrawScale*RebinnedOn(FKeptLo[k], FKeptHi[k], ACopy.Y, ch))
  else
    for j := 0 to High(ACopy.Y) do
      ASeries.AddXY(0.5*(FKeptLo[k][j] + FKeptHi[k][j]), ACopy.Y[j]);
end;

procedure TRBSFrame.Redraw;
var
  i, k, c, c0, c1: Integer;
  byChannel: Boolean;
  scale: Double;
  meas: TDoubleArray;
  s: TLineSeries;
  same: Boolean;

  procedure Fill(ASeries: TLineSeries; const AY: array of Double);
  var
    j, ch: Integer;
  begin
    ASeries.BeginUpdate;
    try
      ASeries.Clear;
      if byChannel then
        for ch := c0 to c1 do ASeries.AddXY(ch, scale*Rebinned(AY, ch))
      else
        for j := 0 to High(AY) do ASeries.AddXY(0.5*(FSimLo[j] + FSimHi[j]), AY[j]);
    finally
      ASeries.EndUpdate;
    end;
  end;

begin
  chtRBS.DisableRedrawing;
  try
    byChannel := (cbRBSAxis.ItemIndex = 1) and (CalGain > 0);
    scale := Ions;
    lblRBSIonsValue.Caption := Format('%.4g', [scale]);
    if byChannel then
    begin
      chtRBS.BottomAxis.Title.Caption := 'Channel';
      chtRBS.LeftAxis.Title.Caption := 'Counts per channel';
    end
    else
    begin
      chtRBS.BottomAxis.Title.Caption := 'Energy (keV)';
      chtRBS.LeftAxis.Title.Caption := 'Counts per ion per bin';
    end;

    // The channels shown: the measurement's, or those the simulation covers
    meas := MeasuredCounts;
    c0 := 0;
    c1 := -1;
    if MeasuredLoaded then
    begin
      c0 := Round(FMeasChannel[0]);
      c1 := Round(FMeasChannel[High(FMeasChannel)]);
    end
    else if (Length(FSimHi) > 0) and (CalGain > 0) then
      c1 := Max(0, Ceil((FSimHi[High(FSimHi)] - CalOffset)/CalGain));

    lsRBSTotal.Clear;
    if Length(FSimTotal) > 0 then Fill(lsRBSTotal, FSimTotal);

    FDrawByChannel := byChannel;
    FDrawScale := scale;
    FDrawC0 := c0;
    FDrawC1 := c1;
    ShowKept(chtRBS, FKeptSeries, FKept, @FillKept);

    // The same partial spectra as last time are refilled; otherwise their series are made again
    same := (Length(FPartSeries) = Length(FSimParts))
            and (clbRBSPartials.Items.Count = Length(FSimParts) + 1);
    for k := 0 to High(FPartSeries) do
      if same and (FPartSeries[k].Title <> FPartNames[k]) then same := False;
    if same then
      for k := 0 to High(FSimParts) do Fill(FPartSeries[k], FSimParts[k])
    else
    begin
      for i := 0 to High(FPartSeries) do FPartSeries[i].Free;
      SetLength(FPartSeries, Length(FSimParts));
      clbRBSPartials.Items.BeginUpdate;
      try
        clbRBSPartials.Items.Clear;
        clbRBSPartials.Items.Add('Total');
        clbRBSPartials.Checked[0] := FHidden.IndexOf('Total') < 0;
        for k := 0 to High(FSimParts) do
        begin
          s := TLineSeries.Create(chtRBS);
          s.Title := FPartNames[k];
          s.LinePen.Color := kPartColors[k mod Length(kPartColors)];
          s.LinePen.Style := psDash;
          chtRBS.AddSeries(s);
          Fill(s, FSimParts[k]);
          FPartSeries[k] := s;
          c := clbRBSPartials.Items.Add(FPartNames[k]);
          clbRBSPartials.Checked[c] := FHidden.IndexOf(FPartNames[k]) < 0;
          s.Active := clbRBSPartials.Checked[c];
        end;
      finally
        clbRBSPartials.Items.EndUpdate;
      end;
    end;
    lsRBSTotal.Active := clbRBSPartials.Checked[0];

    lsRBSMeasured.Clear;
    if byChannel and MeasuredLoaded then
      for i := 0 to High(meas) do lsRBSMeasured.AddXY(FMeasChannel[i], meas[i]);
  finally
    chtRBS.EnableRedrawing;
    chtRBS.Invalidate;
  end;
  ShowChiSquare;
end;

// Reduced chi-square over the window, with the counts as their own variance
procedure TRBSFrame.ShowChiSquare;
var
  meas: TDoubleArray;
  i, n: Integer;
  sum, sim, w: Double;
begin
  lblRBSChi2.Caption := '';
  if not (MeasuredLoaded and (cbRBSAxis.ItemIndex = 1) and (Length(FSimTotal) > 0)) then Exit;
  meas := MeasuredCounts;
  sum := 0;
  n := 0;
  for i := 0 to High(meas) do
  begin
    if (FMeasChannel[i] < spRBSFrom.Value) or (FMeasChannel[i] > spRBSTo.Value) then Continue;
    sim := Ions*Rebinned(FSimTotal, Round(FMeasChannel[i]));
    w := Max(meas[i], 1);
    sum := sum + Sqr(meas[i] - sim)/w;
    Inc(n);
  end;
  if n > 1 then lblRBSChi2.Caption := Format('reduced chi2 = %.3g (%d channels)', [sum/(n - 1), n]);
end;

// The number of ions that best matches the measurement over the window
procedure TRBSFrame.btnRBSFitClick(Sender: TObject);
var
  meas: TDoubleArray;
  i: Integer;
  y, w, num, den, ions_: Double;
begin
  if not MeasuredLoaded or (Length(FSimTotal) = 0) then Exit;
  meas := MeasuredCounts;
  num := 0;
  den := 0;
  for i := 0 to High(meas) do
  begin
    if (FMeasChannel[i] < spRBSFrom.Value) or (FMeasChannel[i] > spRBSTo.Value) then Continue;
    y := Rebinned(FSimTotal, Round(FMeasChannel[i]));
    w := Max(meas[i], 1);
    num := num + meas[i]*y/w;
    den := den + y*y/w;
  end;
  if den <= 0 then Exit;
  ions_ := num/den;
  seRBSCharge.Text := StrataNumToText(ions_*spRBSChargeState.Value*kElementary*1e6) + ' uC';
  Redraw;
end;

procedure TRBSFrame.btnRBSRefreshClick(Sender: TObject);
begin
  Refresh(FRunning);
end;

procedure TRBSFrame.Refresh(ARunning: Boolean);
begin
  FRunning := ARunning;
  ReadSimulation;
  Redraw;
end;

procedure TRBSFrame.PrepareRun;
begin
  FH1InfoValid := False;
  if (FEngine = nil) or (not FEngine.IsOpen) then Exit;
  FH1Info := FEngine.Histogram(kStrataH1RBSId, False);
  FH1InfoValid := True;
end;

// A copy of h1[80] as the last run left it, drawn over the next runs
procedure TRBSFrame.btnRBSKeepClick(Sender: TObject);
var
  copyName, err: String;
begin
  if (FEngine = nil) or (not FEngine.IsOpen) then Exit;
  copyName := '';
  if not InputQuery('Keep a copy', 'Name of the copy of the RBS spectrum (empty: run number):', copyName) then Exit;
  if not FEngine.TryApply(KeepCommand(kStrataH1RBSId, copyName), err) then
    MessageDlg('Strata', 'The spectrum was not kept: ' + err, mtWarning, [mbOK], 0);
  ReadKept;
  Redraw;
end;

procedure TRBSFrame.btnRBSClearKeptClick(Sender: TObject);
var
  err: String;
begin
  if (FEngine = nil) or (not FEngine.IsOpen) then Exit;
  FEngine.TryApply(ClearKeptCommand(kStrataH1RBSId), err);
  ReadKept;
  Redraw;
end;

procedure TRBSFrame.Clear;
begin
  FH1InfoValid := False;
  // The copies lived in the engine, so they went with it
  FKept := nil;
  SetLength(FSimLo, 0);
  SetLength(FSimHi, 0);
  SetLength(FSimTotal, 0);
  SetLength(FSimParts, 0);
  FPartNames.Clear;
  Redraw;
end;

end.
