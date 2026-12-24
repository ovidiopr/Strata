{==============================================================================
  uStrataConfig.pas: a whole Strata set-up, independent of the user interface.

  TStrataConfig is plain data: geometry, materials, beam, physics, spectra
  and where the output goes.  It knows how to write and read itself as XML,
  and how to write and read the equivalent Geant4 macro.

  Keeping it out of the form has two consequences worth the separation.  The
  window stays what it was (widgets that translate into UI commands and
  hold no state of their own) and the file formats can be tested without a
  display, which is what pascal/tests/StrataConfigCheck does.

  Numbers are written with a '.' whatever the user's locale is, for the same
  reason the UI commands are: Geant4 and XML both expect it, and a locale
  with a decimal comma would otherwise produce files that neither can read.
==============================================================================}

unit uStrataConfig;

{$mode objfpc}{$H+}

interface

uses
  Classes, SysUtils, Math, DOM, XMLRead, XMLWrite, uStrataMacro;

const
  StrataConfigVersion = '1';

type
  // A point of a crystal layer's profile of displaced atoms
  TStrataDefectPoint = record
    Depth: Double;       // nm from the layer's front
    Fraction: Double;    // of the atoms, displaced at random
  end;
  TStrataDefectPoints = array of TStrataDefectPoint;

  // One layer of the target, beam enters at index 0
  TStrataLayerDef = record
    Thickness: Double;
    Units: String;
    Material: String;
    // Optional: overrides the material density
    Density: Double;
    DensityUnit: String;
    // Optional: a single crystal, channeling along [u v w]
    Crystal: String;
    Axis: array[0..2] of Integer;
    Tilt: Double;        // deg, of the axis from the layer normal
    Azimuth: Double;     // deg, direction of the tilt
    Defects: TStrataDefectPoints;
  end;

  // One constituent of a user-defined material
  TStrataConstituent = record
    Kind: String;        // 'material', 'element' or 'isotope' (named like U235)
    Name: String;
    Amount: Double;      // mass fraction, or a count when ByAtoms is set
  end;

  // A material built from a density and a list of constituents
  TStrataMaterialDef = record
    Name: String;
    Density: Double;
    DensityUnit: String;
    ByAtoms: Boolean;
    Parts: array of TStrataConstituent;
  end;

  // A test volume: a box where the dose is scored
  TStrataVoxelDef = record
    SizeX, SizeY, SizeZ: Double;
    SizeUnit: String;
    PosX, PosY, PosZ: Double;
    PosUnit: String;
  end;

  // A non-Rutherford cross-section file and the target it is for
  TStrataRBSTable = record
    FileName: String;
    Target: String;       // empty: the file's own target
  end;

  // A material's displacement constants, as set in this configuration
  TStrataDamageDef = record
    Material: String;
    Ed: Double;                  // eV
    EdUnit: String;              // the unit Ed is shown and written in
    HasArc: Boolean;
    ArcB, ArcC: Double;
  end;

  // Where a block of hand-written commands is sent
  TStrataStage = (
    stStart,      // first of all, before the materials and the geometry
    stPreInit,    // last thing before /run/initialize: cuts, EM options
    stBeam,       // after initialisation, before the gun is set up
    stRun         // last thing before /run/beamOn
  );

const
  // What each one is called on the Options tab, and in the saved file
  StrataStageName: array[TStrataStage] of String = (
    'start', 'preinit', 'beam', 'run');
  StrataStageCaption: array[TStrataStage] of String = (
    'At the start', 'Before initialisation',
    'Before the beam', 'Before the run');

type
  // A spectrum that has been switched on
  TStrataSpectrumDef = record
    Id: Integer;
    Bins: Integer;
    Min, Max: Double;
    Units: String;
    // The binning function Geant4 takes after the unit, normally log10
    Fcn: String;
  end;

  { TStrataConfig }

  TStrataConfig = class
  public
    Threads: Integer;

    SizeYZ: Double;
    SizeUnit: String;
    WorldMaterial: String;
    Layers: array of TStrataLayerDef;

    Materials: array of TStrataMaterialDef;
    Voxels: array of TStrataVoxelDef;

    // Per-step track listings
    SavePrimaries: Boolean;
    SaveCascades: Boolean;
    PrimariesName: String;
    CascadesName: String;

    // Pseudo-random generator
    RandomEngine: String;
    RandomSeed1, RandomSeed2: Int64;
    // A fresh stream for every run
    RandomRandomize: Boolean;

    // Magnetic field, as /strata/BField/ takes it
    FieldOn: Boolean;
    FieldBx, FieldBy, FieldBz: Double;
    FieldUnit: String;
    FieldMinStep: Double;
    FieldMinStepUnit: String;
    FieldStepper: Integer;

    // Electric field, as /strata/EField/ takes it
    EFieldOn: Boolean;
    EFieldEx, EFieldEy, EFieldEz: Double;
    EFieldUnit: String;
    EFieldMinStep: Double;
    EFieldMinStepUnit: String;
    EFieldStepper: Integer;

    // Rutherford backscattering, as /strata/rbs/ takes it
    RBSOn: Boolean;
    RBSAngle: Double;
    RBSSolidAngle: Double;
    RBSSolidAngleUnit: String;
    RBSResolution: Double;
    RBSResolutionUnit: String;
    RBSTiltFollowsBeam: Boolean;     // the tilt is the beam angle, and RBSTilt is not used
    RBSTilt: Double;
    RBSScreening: Boolean;
    RBSGeometry: String;             // IBM or Cornell
    RBSResolutionSlope: Double;      // FWHM = resolution + slope*E
    RBSStraggling: Boolean;
    RBSIsotopes: Boolean;
    RBSDeadMaterial: String;         // empty: no dead layer
    RBSDeadThickness: Double;
    RBSDeadThicknessUnit: String;
    RBSTables: array of TStrataRBSTable;

    // Comparison with a measured spectrum, kept by the front end only
    RBSMeasuredFile: String;
    RBSMeasuredColumn: Integer;      // data column, from 1
    RBSCalOffset: Double;            // keV at the left edge of channel 0
    RBSCalGain: Double;              // keV per channel
    RBSCharge: Double;               // uC
    RBSChargeState: Integer;
    RBSFitFrom, RBSFitTo: Integer;   // channels of the chi-square window, 0 0 for all

    DamageOn: Boolean;
    Damage: array of TStrataDamageDef;

    // Atomic de-excitation, as /process/em/ takes it
    EmFluo: Boolean;
    EmAuger: Boolean;
    EmAugerCascade: Boolean;
    EmPixe: Boolean;
    EmDeexIgnoreCut: Boolean;

    // Production cuts
    CutOn: Boolean;
    Cut: Double;
    CutUnit: String;
    ParticleCut: array[0..3] of Double;
    ParticleCutUnit: array[0..3] of String;

    // Tracking limits
    StepMaxOn: Boolean;
    StepMax: Double;
    StepMaxUnit: String;
    KillSecondaries: Integer;        // 0 none, 1 kill and record, 2 kill only

    Particle: String;
    IonZ, IonA, IonQ: Integer;
    Energy: Double;
    EnergyUnit: String;
    BeamRadius: Double;
    // Of the target, in kelvin.  Materials carry their temperature and the
    // thermal neutron kernel reads it off them, so it is a property of the
    // geometry rather than of the physics list
    Temperature: Double;
    // Signed, in degrees, in the x-y plane.  The geometry is symmetric
    // about x, so one angle says everything a direction can say that
    // matters, and the gun moves with it to keep hitting the face centre
    BeamAngle: Double;
    Events: Int64;

    PhysicsList: String;
    OptionalPhysics: TStringList;

    // Commands the panels do not cover
    Commands: array[TStrataStage] of TStringList;

    Spectra: array of TStrataSpectrumDef;

    OutputFolder: String;
    OutputBase: String;

    // Only used when one process hands over to its successor on "new session"

    constructor Create;
    destructor Destroy; override;
    procedure Clear;

    procedure SetLayerCount(ACount: Integer);
    function AddMaterial: Integer;
    function AddVoxel: Integer;
    function AddSpectrum: Integer;
    function IndexOfMaterial(const AName: String): Integer;

    // The /strata/material commands that rebuild every stored material
    procedure MaterialCommands(ALines: TStrings; ASkip: TStrings = nil);
    // Appends one block of hand-written commands, with a heading, if any
    procedure StageCommands(ALines: TStrings; AStage: TStrataStage);
    // The entry for a material, added if there is none
    function DamageFor(const AMaterial: String): Integer;

    // One of the two is used: a stream when there is one, the file otherwise
    procedure WriteXML(AStream: TStream; const AFileName: String);
    procedure SaveToXML(const AFileName: String);
    function HasParticleCut: Boolean;
    function ToText: String;
    procedure LoadFromXML(const AFileName: String);
    // Turns the units only Geant4 knows (megavolt/m, gauss) into the window's
    procedure NormaliseUnits;

    procedure SaveToMacro(const AFileName: String; AWithBeamOn: Boolean = True);
    // Returns the number of command lines that were recognised
    function LoadFromMacro(const AFileName: String; AUnknown: TStrings): Integer;
  end;

// The /analysis/h1/set line for one spectrum
function StrataSpectrumCommand(const ASpectrum: TStrataSpectrumDef): String;

// Locale-proof number conversion
function StrataNumToText(AValue: Double): String;
// A path as a command argument, quoted when it holds blanks
function StrataQuotedPath(const APath: String): String;
// Splits 'path [rest]' or '"path with blanks" [rest]'
procedure StrataSplitPathArgument(const AText: String; out APath, ARest: String);
function StrataTextToNum(const AText: String; ADefault: Double): Double;

// A profile of displaced atoms: depth in nm and fraction per line, # starts a comment
function StrataReadDefectFile(const AFile: String; out APoints: TStrataDefectPoints; out AError: String): Boolean;


// The editors accept almost any unit, but only a few are passed to Geant4
type
  TStrataQuantity = (sqLength, sqEnergy, sqDensity, sqField, sqEField, sqAngle,
                     sqSolidAngle);

const
  // The only four /run/setCutForAGivenParticle accepts
  kCutParticles: array[0..3] of String = ('gamma', 'e-', 'e+', 'proton');

type
  TDoubleArray = array of Double;

// The unit each quantity is measured in internally
function StrataReferenceUnit(AQuantity: TStrataQuantity): String;

// How many reference units one AUnit is
function StrataUnitFactor(AQuantity: TStrataQuantity; const AUnit: String): Double;

// The unit to show Ed in: AUnit when Strata knows it, eV otherwise
function StrataEdUnit(const AUnit: String): String;

// Ed, kept in eV, expressed in AUnit
function StrataEdInUnit(AEdeV: Double; const AUnit: String): Double;

// The units offered for AQuantity, separated by single spaces
function StrataUnitsOffered(AQuantity: TStrataQuantity): String;

// The problem's own unit for AQuantity
function StrataProblemUnit(AQuantity: TStrataQuantity; const AValues: array of Double): String;

// The spellings that differ between the two vocabularies
function StrataG4UnitSpelling(const AUnit: String): String;

// Splits an isotope name such as U235, 235U or U-235 into symbol and mass number
function StrataSplitIsotope(const AName: String; out ASymbol: String; out AMass: Integer): Boolean;

// The name an isotope constituent is shown and stored with, for instance U235
function StrataIsotopeName(const ASymbol: String; AMass: Integer): String;

// The other direction, for text going INTO a value-and-unit box
function StrataSciUnitSpelling(const AText: String): String;

implementation

type
  TStrataUnitRec = record
    Quantity: TStrataQuantity;
    Symbol: String;      // as Geant4 spells it
    Factor: Double;      // in the quantity's reference unit
  end;

const
  // Every symbol here is one Geant4 accepts
  kStrataUnits: array[0..17] of TStrataUnitRec = (
    (Quantity: sqLength;  Symbol: 'nm';    Factor: 1e-6),
    (Quantity: sqLength;  Symbol: 'um';    Factor: 1e-3),
    (Quantity: sqLength;  Symbol: 'mm';    Factor: 1),
    (Quantity: sqLength;  Symbol: 'cm';    Factor: 10),
    (Quantity: sqLength;  Symbol: 'm';     Factor: 1e3),
    (Quantity: sqLength;  Symbol: 'km';    Factor: 1e6),
    (Quantity: sqEnergy;  Symbol: 'eV';    Factor: 1e-6),
    (Quantity: sqEnergy;  Symbol: 'keV';   Factor: 1e-3),
    (Quantity: sqEnergy;  Symbol: 'MeV';   Factor: 1),
    (Quantity: sqEnergy;  Symbol: 'GeV';   Factor: 1e3),
    (Quantity: sqDensity; Symbol: 'g/cm3'; Factor: 1),
    (Quantity: sqField;   Symbol: 'T';     Factor: 1),
    (Quantity: sqEField;  Symbol: 'V/m';   Factor: 1),
    (Quantity: sqEField;  Symbol: 'kV/m';  Factor: 1e3),
    (Quantity: sqEField;  Symbol: 'MV/m';  Factor: 1e6),
    (Quantity: sqAngle;   Symbol: 'deg';   Factor: 1),
    (Quantity: sqSolidAngle; Symbol: 'msr'; Factor: 1),
    (Quantity: sqSolidAngle; Symbol: 'sr';  Factor: 1e3));

var
  CfgFmt: TFormatSettings;

function StrataReferenceUnit(AQuantity: TStrataQuantity): String;
var
  i: Integer;
begin
  Result := '';
  for i := Low(kStrataUnits) to High(kStrataUnits) do
    if (kStrataUnits[i].Quantity = AQuantity) and (kStrataUnits[i].Factor = 1) then
      Exit(kStrataUnits[i].Symbol);
end;

function StrataUnitFactor(AQuantity: TStrataQuantity; const AUnit: String): Double;
var
  i: Integer;
  want: String;
begin
  Result := 0;
  want := StrataG4UnitSpelling(AUnit);
  for i := Low(kStrataUnits) to High(kStrataUnits) do
    if (kStrataUnits[i].Quantity = AQuantity)
       and (kStrataUnits[i].Symbol = want) then
      Exit(kStrataUnits[i].Factor);
end;

type
  TStrataUnitAlias = record
    Quantity: TStrataQuantity;
    Name: String;        // as Geant4 also takes it
    Symbol: String;      // in kStrataUnits
    Factor: Double;      // of the symbol
  end;

const
  // Geant4's long names, and its symbols that the window does not offer
  kStrataAliases: array[0..32] of TStrataUnitAlias = (
    (Quantity: sqLength;  Name: 'nanometer';         Symbol: 'nm';    Factor: 1),
    (Quantity: sqLength;  Name: 'micrometer';        Symbol: 'um';    Factor: 1),
    (Quantity: sqLength;  Name: 'millimeter';        Symbol: 'mm';    Factor: 1),
    (Quantity: sqLength;  Name: 'centimeter';        Symbol: 'cm';    Factor: 1),
    (Quantity: sqLength;  Name: 'meter';             Symbol: 'm';     Factor: 1),
    (Quantity: sqLength;  Name: 'kilometer';         Symbol: 'km';    Factor: 1),
    (Quantity: sqLength;  Name: 'angstrom';          Symbol: 'nm';    Factor: 0.1),
    (Quantity: sqLength;  Name: 'Ang';               Symbol: 'nm';    Factor: 0.1),
    (Quantity: sqLength;  Name: 'fermi';             Symbol: 'nm';    Factor: 1e-6),
    (Quantity: sqLength;  Name: 'fm';                Symbol: 'nm';    Factor: 1e-6),
    (Quantity: sqEnergy;  Name: 'electronvolt';      Symbol: 'eV';    Factor: 1),
    (Quantity: sqEnergy;  Name: 'kiloelectronvolt';  Symbol: 'keV';   Factor: 1),
    (Quantity: sqEnergy;  Name: 'megaelectronvolt';  Symbol: 'MeV';   Factor: 1),
    (Quantity: sqEnergy;  Name: 'gigaelectronvolt';  Symbol: 'GeV';   Factor: 1),
    (Quantity: sqEnergy;  Name: 'teraelectronvolt';  Symbol: 'GeV';   Factor: 1e3),
    (Quantity: sqEnergy;  Name: 'TeV';               Symbol: 'GeV';   Factor: 1e3),
    (Quantity: sqDensity; Name: 'mg/cm3';            Symbol: 'g/cm3'; Factor: 1e-3),
    (Quantity: sqDensity; Name: 'kg/m3';             Symbol: 'g/cm3'; Factor: 1e-3),
    (Quantity: sqField;   Name: 'tesla';             Symbol: 'T';     Factor: 1),
    (Quantity: sqField;   Name: 'kilogauss';         Symbol: 'T';     Factor: 0.1),
    (Quantity: sqField;   Name: 'kG';                Symbol: 'T';     Factor: 0.1),
    (Quantity: sqField;   Name: 'gauss';             Symbol: 'T';     Factor: 1e-4),
    (Quantity: sqField;   Name: 'G';                 Symbol: 'T';     Factor: 1e-4),
    (Quantity: sqEField;  Name: 'volt/m';            Symbol: 'V/m';   Factor: 1),
    (Quantity: sqEField;  Name: 'kilovolt/m';        Symbol: 'kV/m';  Factor: 1),
    (Quantity: sqEField;  Name: 'megavolt/m';        Symbol: 'MV/m';  Factor: 1),
    (Quantity: sqAngle;   Name: 'degree';            Symbol: 'deg';   Factor: 1),
    (Quantity: sqAngle;   Name: 'rad';               Symbol: 'deg';   Factor: 180/Pi),
    (Quantity: sqAngle;   Name: 'radian';            Symbol: 'deg';   Factor: 180/Pi),
    (Quantity: sqAngle;   Name: 'mrad';              Symbol: 'deg';   Factor: 0.18/Pi),
    (Quantity: sqAngle;   Name: 'milliradian';       Symbol: 'deg';   Factor: 0.18/Pi),
    (Quantity: sqSolidAngle; Name: 'steradian';      Symbol: 'sr';    Factor: 1),
    (Quantity: sqSolidAngle; Name: 'millisteradian'; Symbol: 'msr';   Factor: 1));

// The unit of a macro command as the configuration keeps it, and what its
// numbers are multiplied by.  ADefault is the one Geant4 takes when the
// command gives none; a unit neither table knows stays as it is written
function StrataMacroUnit(AQuantity: TStrataQuantity; const AUnit, ADefault: String; out AFactor: Double): String;
var
  i: Integer;
begin
  AFactor := 1;
  Result := StrataG4UnitSpelling(AUnit);
  if Result = '' then Result := ADefault;
  if StrataUnitFactor(AQuantity, Result) > 0 then Exit;
  for i := Low(kStrataAliases) to High(kStrataAliases) do
    if (kStrataAliases[i].Quantity = AQuantity) and (kStrataAliases[i].Name = Result) then
    begin
      AFactor := kStrataAliases[i].Factor;
      Exit(kStrataAliases[i].Symbol);
    end;
end;

function StrataEdUnit(const AUnit: String): String;
begin
  if StrataUnitFactor(sqEnergy, AUnit) > 0 then
    Result := StrataG4UnitSpelling(AUnit)
  else
    Result := 'eV';
end;

function StrataEdInUnit(AEdeV: Double; const AUnit: String): Double;
begin
  Result := AEdeV*StrataUnitFactor(sqEnergy, 'eV')/StrataUnitFactor(sqEnergy, StrataEdUnit(AUnit));
end;

function StrataUnitsOffered(AQuantity: TStrataQuantity): String;
var
  i: Integer;
begin
  Result := '';
  for i := Low(kStrataUnits) to High(kStrataUnits) do
    if kStrataUnits[i].Quantity = AQuantity then
    begin
      if Result <> '' then Result := Result + ' ';
      Result := Result + kStrataUnits[i].Symbol;
    end;
end;

function StrataProblemUnit(AQuantity: TStrataQuantity;
  const AValues: array of Double): String;
var
  i, j, n: Integer;
  score, best: Double;
begin
  Result := StrataReferenceUnit(AQuantity);
  best := -1;
  for i := Low(kStrataUnits) to High(kStrataUnits) do
  begin
    if kStrataUnits[i].Quantity <> AQuantity then Continue;
    // How far this unit leaves the whole set from unity
    score := 0;
    n := 0;
    for j := Low(AValues) to High(AValues) do
      if AValues[j] <> 0 then
      begin
        score := score + Abs(Log10(Abs(AValues[j]) / kStrataUnits[i].Factor));
        Inc(n);
      end;
    if n = 0 then Exit;            // nothing to judge by; the reference unit
    if (best < 0) or (score < best) then
    begin
      best := score;
      Result := kStrataUnits[i].Symbol;
    end;
  end;
end;

function StrataNumToText(AValue: Double): String;
begin
  Result := FloatToStrF(AValue, ffGeneral, 7, 0, CfgFmt);
end;

function StrataReadDefectFile(const AFile: String; out APoints: TStrataDefectPoints; out AError: String): Boolean;
var
  lines, words: TStringList;
  i, k, hash: Integer;
  line: String;
  depth, fraction: Double;
begin
  Result := False;
  AError := '';
  SetLength(APoints, 0);
  lines := TStringList.Create;
  words := TStringList.Create;
  try
    try
      lines.LoadFromFile(AFile);
    except
      on E: Exception do
      begin
        AError := 'Cannot read ' + AFile + ': ' + E.Message;
        Exit;
      end;
    end;
    words.Delimiter := ' ';
    words.StrictDelimiter := False;
    for i := 0 to lines.Count - 1 do
    begin
      line := lines[i];
      hash := Pos('#', line);
      if hash > 0 then line := Copy(line, 1, hash - 1);
      line := Trim(StringReplace(StringReplace(line, #9, ' ', [rfReplaceAll]), ',', ' ', [rfReplaceAll]));
      if line = '' then Continue;
      words.DelimitedText := line;
      if words.Count < 2 then
      begin
        AError := Format('Line %d of %s has no fraction', [i + 1, AFile]);
        Exit;
      end;
      depth := StrataTextToNum(words[0], -1);
      fraction := StrataTextToNum(words[1], -1);
      if (depth < 0) or (fraction < 0) or (fraction > 1) then
      begin
        AError := Format('Line %d of %s: the depth must be positive and the fraction between 0 and 1',
                         [i + 1, AFile]);
        Exit;
      end;
      k := Length(APoints);
      SetLength(APoints, k + 1);
      APoints[k].Depth := depth;
      APoints[k].Fraction := fraction;
    end;
    if Length(APoints) = 0 then
    begin
      AError := AFile + ' has no points';
      Exit;
    end;
    Result := True;
  finally
    words.Free;
    lines.Free;
  end;
end;

// An angle as /strata commands write it, in degrees
function AngleInDegrees(AValue: Double; const AUnit: String): Double;
var
  f: Double;
begin
  StrataMacroUnit(sqAngle, AUnit, 'deg', f);
  Result := AValue*f;
end;

function StrataTextToNum(const AText: String; ADefault: Double): Double;
begin
  Result := StrToFloatDef(Trim(AText), ADefault, CfgFmt);
end;

function StrataG4UnitSpelling(const AUnit: String): String;
begin
  Result := StringReplace(Trim(AUnit), 'µ', 'u', [rfReplaceAll]);
  Result := StringReplace(Result, 'Å', 'Ang', [rfReplaceAll]);
  Result := StringReplace(Result, '^', '', [rfReplaceAll]);
end;

function StrataSplitIsotope(const AName: String; out ASymbol: String; out AMass: Integer): Boolean;
var
  s, digits, letters: String;
  i, at: Integer;
begin
  Result := False;
  ASymbol := '';
  AMass := 0;
  s := StringReplace(Trim(AName), '-', '', [rfReplaceAll]);
  if Copy(s, 1, 3) = 'G4_' then Delete(s, 1, 3);
  digits := '';
  letters := '';
  for i := 1 to Length(s) do
    if s[i] in ['0'..'9'] then
      digits := digits + s[i]
    else if s[i] in ['A'..'Z', 'a'..'z'] then
      letters := letters + s[i]
    else
      Exit;
  if (digits = '') or (letters = '') or (Length(letters) > 2) then Exit;
  // The mass number comes first or last, never in the middle
  at := Pos(digits, s);
  if (at <> 1) and (at <> Length(s) - Length(digits) + 1) then Exit;
  ASymbol := UpperCase(letters[1]) + LowerCase(Copy(letters, 2, 1));
  AMass := StrToIntDef(digits, 0);
  Result := AMass > 0;
end;

function StrataIsotopeName(const ASymbol: String; AMass: Integer): String;
begin
  Result := ASymbol + IntToStr(AMass);
end;

function StrataSciUnitSpelling(const AText: String): String;
var
  i: Integer;
  c: Char;
begin
  // A digit straight after a letter is an exponent (cm3 or m2)
  Result := '';
  for i := 1 to Length(AText) do
  begin
    c := AText[i];
    if (i > 1) and (c in ['0'..'9']) and (AText[i - 1] in ['a'..'z', 'A'..'Z'])
       and not ((AText[i - 1] in ['e', 'E']) and (i > 2)
                and (AText[i - 2] in ['0'..'9', '.'])) then
      Result := Result + '^';
    Result := Result + c;
  end;
  Result := StringReplace(Result, 'Ang', 'Å', [rfReplaceAll]);
end;

// A path as a command argument, quoted when it holds blanks
function StrataQuotedPath(const APath: String): String;
begin
  if (Pos(' ', APath) > 0) or (Pos(#9, APath) > 0) then
    Result := '"' + APath + '"'
  else
    Result := APath;
end;

// Splits 'path [rest]' or '"path with blanks" [rest]'
procedure StrataSplitPathArgument(const AText: String; out APath, ARest: String);
var
  close: Integer;
begin
  APath := '';
  ARest := '';
  if AText = '' then Exit;
  if AText[1] = '"' then
  begin
    close := Pos('"', Copy(AText, 2, MaxInt));
    if close = 0 then
    begin
      APath := Copy(AText, 2, MaxInt);
      Exit;
    end;
    APath := Copy(AText, 2, close - 1);
    ARest := Trim(Copy(AText, close + 2, MaxInt));
  end
  else
  begin
    close := Pos(' ', AText);
    if close = 0 then
    begin
      APath := AText;
      Exit;
    end;
    APath := Copy(AText, 1, close - 1);
    ARest := Trim(Copy(AText, close + 1, MaxInt));
  end;
end;

// Splits a command line into its words
procedure SplitWords(const ALine: String; AWords: TStrings);
var
  i, start: Integer;
begin
  AWords.Clear;
  i := 1;
  while i <= Length(ALine) do
  begin
    while (i <= Length(ALine)) and (ALine[i] in [' ', #9]) do Inc(i);
    if i > Length(ALine) then Break;
    start := i;
    while (i <= Length(ALine)) and not (ALine[i] in [' ', #9]) do Inc(i);
    AWords.Add(Copy(ALine, start, i - start));
  end;
end;

function WordAt(AWords: TStrings; AIndex: Integer): String;
begin
  if (AIndex >= 0) and (AIndex < AWords.Count) then
    Result := AWords[AIndex]
  else
    Result := '';
end;

{==============================================================================
  TStrataConfig
==============================================================================}

constructor TStrataConfig.Create;
var
  stage: TStrataStage;
begin
  inherited Create;
  OptionalPhysics := TStringList.Create;
  for stage := Low(TStrataStage) to High(TStrataStage) do
    Commands[stage] := TStringList.Create;
  Clear;
end;

destructor TStrataConfig.Destroy;
var
  stage: TStrataStage;
begin
  for stage := Low(TStrataStage) to High(TStrataStage) do
    Commands[stage].Free;
  OptionalPhysics.Free;
  inherited Destroy;
end;

procedure TStrataConfig.Clear;
var
  stage: TStrataStage;
  i: Integer;
begin
  for stage := Low(TStrataStage) to High(TStrataStage) do
    Commands[stage].Clear;

  Threads := 2;

  SizeYZ := 1;
  SizeUnit := 'cm';
  WorldMaterial := 'G4_Galactic';
  SetLength(Layers, 0);

  SetLength(Materials, 0);
  SetLength(Voxels, 0);

  SavePrimaries := False;
  SaveCascades := False;
  PrimariesName := 'primaries.txt';
  CascadesName := 'cascades.txt';

  RandomEngine := 'ranecu';
  RandomSeed1 := 0;
  RandomSeed2 := 0;
  RandomRandomize := True;

  // No field unless one is asked for
  FieldOn := False;
  FieldBx := 0;
  FieldBy := 0;
  FieldBz := 0;
  FieldUnit := 'T';
  FieldMinStep := 1.0;
  FieldMinStepUnit := 'mm';
  FieldStepper := 17;

  EFieldOn := False;
  EFieldEx := 0;
  EFieldEy := 0;
  EFieldEz := 0;
  EFieldUnit := 'kV/m';
  EFieldMinStep := 1.0;
  EFieldMinStepUnit := 'mm';
  EFieldStepper := 4;

  // RBSDetector's defaults
  RBSOn := False;
  RBSAngle := 165;
  RBSSolidAngle := 1;
  RBSSolidAngleUnit := 'msr';
  RBSResolution := 15;
  RBSResolutionUnit := 'keV';
  RBSTiltFollowsBeam := True;
  RBSTilt := 0;
  RBSScreening := True;
  RBSGeometry := 'IBM';
  RBSResolutionSlope := 0;
  RBSStraggling := True;
  RBSIsotopes := True;
  RBSDeadMaterial := '';
  RBSDeadThickness := 0;
  RBSDeadThicknessUnit := 'nm';
  SetLength(RBSTables, 0);
  RBSMeasuredFile := '';
  RBSMeasuredColumn := 1;
  RBSCalOffset := 0;
  RBSCalGain := 1;
  RBSCharge := 10;
  RBSChargeState := 1;
  RBSFitFrom := 0;
  RBSFitTo := 0;

  DamageOn := False;
  SetLength(Damage, 0);

  // Geant4's own defaults, measured: every one of these is off
  EmFluo := False;
  EmAuger := False;
  EmAugerCascade := False;
  EmPixe := False;
  EmDeexIgnoreCut := False;

  // PhysicsList sets the default cut to 1 nm
  CutOn := False;
  Cut := 1;
  CutUnit := 'nm';
  for i := 0 to High(ParticleCut) do
  begin
    ParticleCut[i] := 0;
    ParticleCutUnit[i] := '';
  end;

  StepMaxOn := False;
  StepMax := 1;
  StepMaxUnit := 'um';
  KillSecondaries := 0;

  Particle := 'proton';
  IonZ := 14;
  IonA := 28;
  IonQ := -1;
  Energy := 1;
  EnergyUnit := 'MeV';
  BeamRadius := 0;
  BeamAngle := 0;
  Temperature := 293.15;
  Events := 1000;

  PhysicsList := 'standardNR';
  OptionalPhysics.Clear;

  SetLength(Spectra, 0);

  OutputFolder := '';
  OutputBase := 'strata';

end;

procedure TStrataConfig.SetLayerCount(ACount: Integer);
var
  old, i: Integer;
begin
  if ACount < 0 then ACount := 0;
  old := Length(Layers);
  SetLength(Layers, ACount);
  for i := old to ACount - 1 do
  begin
    Layers[i].Thickness := 20;
    Layers[i].Units := 'um';
    Layers[i].Material := 'G4_SILICON_DIOXIDE';
    Layers[i].Density := 0;
    Layers[i].DensityUnit := 'g/cm3';
    Layers[i].Crystal := '';
    Layers[i].Axis[0] := 0;
    Layers[i].Axis[1] := 0;
    Layers[i].Axis[2] := 1;
    Layers[i].Tilt := 0;
    Layers[i].Azimuth := 0;
    SetLength(Layers[i].Defects, 0);
  end;
end;

function TStrataConfig.AddMaterial: Integer;
begin
  Result := Length(Materials);
  SetLength(Materials, Result + 1);
  Materials[Result].Density := 1;
  Materials[Result].DensityUnit := 'g/cm3';
  Materials[Result].ByAtoms := False;
  SetLength(Materials[Result].Parts, 0);
end;

function TStrataConfig.AddVoxel: Integer;
begin
  Result := Length(Voxels);
  SetLength(Voxels, Result + 1);
  Voxels[Result].SizeUnit := 'um';
  Voxels[Result].PosUnit := 'um';
end;

function TStrataConfig.AddSpectrum: Integer;
begin
  Result := Length(Spectra);
  SetLength(Spectra, Result + 1);
  Spectra[Result].Bins := 100;
  Spectra[Result].Min := 0;
  Spectra[Result].Max := 1;
end;

function TStrataConfig.IndexOfMaterial(const AName: String): Integer;
var
  i: Integer;
begin
  for i := 0 to High(Materials) do
    if SameText(Materials[i].Name, AName) then Exit(i);
  Result := -1;
end;

procedure TStrataConfig.MaterialCommands(ALines: TStrings; ASkip: TStrings);
var
  i, p, mass: Integer;
  sym: String;
begin
  for i := 0 to High(Materials) do
  begin
    // Something already defined in the running session must not be defined again
    if (ASkip <> nil) and (ASkip.IndexOf(Materials[i].Name) >= 0) then Continue;
    ALines.Add(Format('/strata/material/create %s %s %s',
                      [Materials[i].Name, StrataNumToText(Materials[i].Density),
                      StrataG4UnitSpelling(Materials[i].DensityUnit)]));
    for p := 0 to High(Materials[i].Parts) do
      if Materials[i].ByAtoms then
        ALines.Add(Format('/strata/material/addElementByAtoms %s %d',
                          [Materials[i].Parts[p].Name, Round(Materials[i].Parts[p].Amount)]))
      else if SameText(Materials[i].Parts[p].Kind, 'isotope')
              and StrataSplitIsotope(Materials[i].Parts[p].Name, sym, mass) then
        ALines.Add(Format('/strata/material/addIsotope %s %d %s',
                          [sym, mass, StrataNumToText(Materials[i].Parts[p].Amount)]))
      else if SameText(Materials[i].Parts[p].Kind, 'element') then
        ALines.Add(Format('/strata/material/addElement %s %s',
                          [Materials[i].Parts[p].Name, StrataNumToText(Materials[i].Parts[p].Amount)]))
      else
        ALines.Add(Format('/strata/material/addMaterial %s %s',
                          [Materials[i].Parts[p].Name, StrataNumToText(Materials[i].Parts[p].Amount)]));
    ALines.Add('/strata/material/build');
  end;
end;

{------------------------------------------------------------------------------
  XML
------------------------------------------------------------------------------}

// A particle name as an XML attribute can use
function TrueWord(const AWord: String): Boolean;
begin
  Result := (AWord = '') or SameText(AWord, 'true') or (AWord = '1');
end;

function IndexOfCutParticle(const AName: String): Integer;
begin
  for Result := Low(kCutParticles) to High(kCutParticles) do
    if SameText(kCutParticles[Result], AName) then Exit;
  Result := -1;
end;

function XmlName(const AParticle: String): String;
begin
  Result := StringReplace(AParticle, '+', 'plus', [rfReplaceAll]);
  Result := StringReplace(Result, '-', 'minus', [rfReplaceAll]);
end;

procedure TStrataConfig.WriteXML(AStream: TStream; const AFileName: String);
var
  doc: TXMLDocument;
  root, node, sub, part, cry, def: TDOMElement;
  i, j, p: Integer;
  stage: TStrataStage;

  function Elem(AParent: TDOMElement; const AName: String): TDOMElement;
  begin
    Result := doc.CreateElement(UTF8Decode(AName));
    AParent.AppendChild(Result);
  end;

  procedure Attr(AElem: TDOMElement; const AName, AValue: String);
  begin
    AElem.SetAttribute(UTF8Decode(AName), UTF8Decode(AValue));
  end;

  procedure AttrNum(AElem: TDOMElement; const AName: String; AValue: Double);
  begin
    Attr(AElem, AName, StrataNumToText(AValue));
  end;

  // The file keeps words rather than 0/1, as the composition attribute does
  function BoolWord(AValue: Boolean): String;
  begin
    if AValue then Result := 'yes' else Result := 'no';
  end;

  procedure AttrInt(AElem: TDOMElement; const AName: String; AValue: Int64);
  begin
    Attr(AElem, AName, IntToStr(AValue));
  end;

begin
  doc := TXMLDocument.Create;
  try
    root := doc.CreateElement('strata-configuration');
    Attr(root, 'version', StrataConfigVersion);
    doc.AppendChild(root);

    node := Elem(root, 'engine');
    AttrInt(node, 'threads', Threads);

    node := Elem(root, 'geometry');
    AttrNum(node, 'transverseSize', SizeYZ);
    AttrNum(node, 'temperature', Temperature);
    Attr(node, 'transverseSizeUnit', SizeUnit);
    Attr(node, 'worldMaterial', WorldMaterial);
    for i := 0 to High(Layers) do
    begin
      sub := Elem(node, 'layer');
      AttrInt(sub, 'index', i);
      AttrNum(sub, 'thickness', Layers[i].Thickness);
      Attr(sub, 'unit', Layers[i].Units);
      Attr(sub, 'material', Layers[i].Material);
      if Layers[i].Density > 0 then
      begin
        AttrNum(sub, 'density', Layers[i].Density);
        Attr(sub, 'densityUnit', Layers[i].DensityUnit);
      end;
      if Layers[i].Crystal <> '' then
      begin
        cry := Elem(sub, 'crystal');
        Attr(cry, 'name', Layers[i].Crystal);
        AttrInt(cry, 'u', Layers[i].Axis[0]);
        AttrInt(cry, 'v', Layers[i].Axis[1]);
        AttrInt(cry, 'w', Layers[i].Axis[2]);
        AttrNum(cry, 'tilt', Layers[i].Tilt);
        AttrNum(cry, 'azimuth', Layers[i].Azimuth);
        for j := 0 to High(Layers[i].Defects) do
        begin
          def := Elem(cry, 'defect');
          AttrNum(def, 'depth', Layers[i].Defects[j].Depth);
          AttrNum(def, 'fraction', Layers[i].Defects[j].Fraction);
        end;
      end;
    end;

    node := Elem(root, 'materials');
    for i := 0 to High(Materials) do
    begin
      sub := Elem(node, 'material');
      Attr(sub, 'name', Materials[i].Name);
      AttrNum(sub, 'density', Materials[i].Density);
      Attr(sub, 'densityUnit', Materials[i].DensityUnit);
      if Materials[i].ByAtoms then
        Attr(sub, 'composition', 'atoms')
      else
        Attr(sub, 'composition', 'massFractions');
      for p := 0 to High(Materials[i].Parts) do
      begin
        part := Elem(sub, 'constituent');
        Attr(part, 'kind', Materials[i].Parts[p].Kind);
        Attr(part, 'name', Materials[i].Parts[p].Name);
        AttrNum(part, 'amount', Materials[i].Parts[p].Amount);
      end;
    end;

    node := Elem(root, 'voxels');
    for i := 0 to High(Voxels) do
    begin
      sub := Elem(node, 'voxel');
      AttrInt(sub, 'index', i);
      AttrNum(sub, 'sizeX', Voxels[i].SizeX);
      AttrNum(sub, 'sizeY', Voxels[i].SizeY);
      AttrNum(sub, 'sizeZ', Voxels[i].SizeZ);
      Attr(sub, 'sizeUnit', Voxels[i].SizeUnit);
      AttrNum(sub, 'posX', Voxels[i].PosX);
      AttrNum(sub, 'posY', Voxels[i].PosY);
      AttrNum(sub, 'posZ', Voxels[i].PosZ);
      Attr(sub, 'posUnit', Voxels[i].PosUnit);
    end;

    node := Elem(root, 'tracks');
    Attr(node, 'primaries', BoolWord(SavePrimaries));
    Attr(node, 'primariesFile', PrimariesName);
    Attr(node, 'cascades', BoolWord(SaveCascades));
    Attr(node, 'cascadesFile', CascadesName);

    node := Elem(root, 'random');
    Attr(node, 'engine', RandomEngine);
    if RandomRandomize then
      Attr(node, 'seeding', 'perRun')
    else
      Attr(node, 'seeding', 'fixed');
    AttrInt(node, 'seed1', RandomSeed1);
    AttrInt(node, 'seed2', RandomSeed2);

    if FieldOn then
    begin
      node := Elem(root, 'field');
      AttrNum(node, 'bx', FieldBx);
      AttrNum(node, 'by', FieldBy);
      AttrNum(node, 'bz', FieldBz);
      Attr(node, 'unit', FieldUnit);
      AttrNum(node, 'minStep', FieldMinStep);
      Attr(node, 'minStepUnit', FieldMinStepUnit);
      AttrInt(node, 'stepper', FieldStepper);
    end;

    if EFieldOn then
    begin
      node := Elem(root, 'efield');
      AttrNum(node, 'ex', EFieldEx);
      AttrNum(node, 'ey', EFieldEy);
      AttrNum(node, 'ez', EFieldEz);
      Attr(node, 'unit', EFieldUnit);
      AttrNum(node, 'minStep', EFieldMinStep);
      Attr(node, 'minStepUnit', EFieldMinStepUnit);
      AttrInt(node, 'stepper', EFieldStepper);
    end;

    if RBSOn or (Length(RBSTables) > 0) or (RBSMeasuredFile <> '') then
    begin
      node := Elem(root, 'rbs');
      Attr(node, 'enabled', BoolWord(RBSOn));
      AttrNum(node, 'angle', RBSAngle);
      AttrNum(node, 'solidAngle', RBSSolidAngle);
      Attr(node, 'solidAngleUnit', RBSSolidAngleUnit);
      AttrNum(node, 'resolution', RBSResolution);
      Attr(node, 'resolutionUnit', RBSResolutionUnit);
      Attr(node, 'tiltFollowsBeam', BoolWord(RBSTiltFollowsBeam));
      AttrNum(node, 'tilt', RBSTilt);
      Attr(node, 'screening', BoolWord(RBSScreening));
      Attr(node, 'geometry', RBSGeometry);
      AttrNum(node, 'resolutionSlope', RBSResolutionSlope);
      Attr(node, 'straggling', BoolWord(RBSStraggling));
      Attr(node, 'isotopes', BoolWord(RBSIsotopes));
      if RBSDeadMaterial <> '' then
      begin
        Attr(node, 'deadLayer', RBSDeadMaterial);
        AttrNum(node, 'deadLayerThickness', RBSDeadThickness);
        Attr(node, 'deadLayerUnit', RBSDeadThicknessUnit);
      end;
      for i := 0 to High(RBSTables) do
      begin
        sub := Elem(node, 'crossSection');
        Attr(sub, 'file', RBSTables[i].FileName);
        if RBSTables[i].Target <> '' then Attr(sub, 'target', RBSTables[i].Target);
      end;
      sub := Elem(node, 'comparison');
      Attr(sub, 'file', RBSMeasuredFile);
      AttrInt(sub, 'column', RBSMeasuredColumn);
      AttrNum(sub, 'offset', RBSCalOffset);
      AttrNum(sub, 'gain', RBSCalGain);
      AttrNum(sub, 'charge', RBSCharge);
      AttrInt(sub, 'chargeState', RBSChargeState);
      AttrInt(sub, 'from', RBSFitFrom);
      AttrInt(sub, 'to', RBSFitTo);
    end;

    if DamageOn or (Length(Damage) > 0) then
    begin
      node := Elem(root, 'damage');
      Attr(node, 'enabled', BoolWord(DamageOn));
      for i := 0 to High(Damage) do
      begin
        sub := Elem(node, 'material');
        Attr(sub, 'name', Damage[i].Material);
        AttrNum(sub, 'ed', Damage[i].Ed);
        if StrataEdUnit(Damage[i].EdUnit) <> 'eV' then
          Attr(sub, 'edUnit', StrataEdUnit(Damage[i].EdUnit));
        if Damage[i].HasArc then
        begin
          AttrNum(sub, 'b', Damage[i].ArcB);
          AttrNum(sub, 'c', Damage[i].ArcC);
        end;
      end;
    end;

    if EmFluo or EmAuger or EmAugerCascade or EmPixe or EmDeexIgnoreCut then
    begin
      node := Elem(root, 'deexcitation');
      Attr(node, 'fluo', BoolWord(EmFluo));
      Attr(node, 'auger', BoolWord(EmAuger));
      Attr(node, 'augerCascade', BoolWord(EmAugerCascade));
      Attr(node, 'pixe', BoolWord(EmPixe));
      Attr(node, 'ignoreCut', BoolWord(EmDeexIgnoreCut));
    end;

    if CutOn or HasParticleCut or StepMaxOn or (KillSecondaries <> 0) then
    begin
      node := Elem(root, 'tracking');
      if CutOn then
      begin
        AttrNum(node, 'cut', Cut);
        Attr(node, 'cutUnit', CutUnit);
      end;
      for i := 0 to High(ParticleCut) do
        if ParticleCutUnit[i] <> '' then
        begin
          AttrNum(node, 'cut_' + XmlName(kCutParticles[i]), ParticleCut[i]);
          Attr(node, 'cutUnit_' + XmlName(kCutParticles[i]), ParticleCutUnit[i]);
        end;
      if StepMaxOn then
      begin
        AttrNum(node, 'stepMax', StepMax);
        Attr(node, 'stepMaxUnit', StepMaxUnit);
      end;
      AttrInt(node, 'killSecondaries', KillSecondaries);
    end;

    node := Elem(root, 'beam');
    Attr(node, 'particle', Particle);
    AttrNum(node, 'energy', Energy);
    Attr(node, 'energyUnit', EnergyUnit);
    AttrNum(node, 'radius', BeamRadius);
    AttrNum(node, 'angle', BeamAngle);
    AttrInt(node, 'events', Events);
    sub := Elem(node, 'ion');
    AttrInt(sub, 'z', IonZ);
    AttrInt(sub, 'a', IonA);
    AttrInt(sub, 'charge', IonQ);

    node := Elem(root, 'physics');
    Attr(node, 'list', PhysicsList);
    for i := 0 to OptionalPhysics.Count - 1 do
    begin
      sub := Elem(node, 'optional');
      Attr(sub, 'name', OptionalPhysics[i]);
    end;

    node := Elem(root, 'spectra');
    for i := 0 to High(Spectra) do
    begin
      sub := Elem(node, 'spectrum');
      AttrInt(sub, 'id', Spectra[i].Id);
      AttrInt(sub, 'bins', Spectra[i].Bins);
      AttrNum(sub, 'min', Spectra[i].Min);
      AttrNum(sub, 'max', Spectra[i].Max);
      Attr(sub, 'unit', Spectra[i].Units);
      Attr(sub, 'fcn', Spectra[i].Fcn);
    end;

    // Hand-written commands, one element per stage, the text kept verbatim
    for stage := Low(TStrataStage) to High(TStrataStage) do
      if Trim(Commands[stage].Text) <> '' then
      begin
        node := Elem(root, 'commands');
        Attr(node, 'stage', StrataStageName[stage]);
        node.AppendChild(doc.CreateTextNode(UTF8Decode(Commands[stage].Text)));
      end;

    node := Elem(root, 'output');
    Attr(node, 'folder', OutputFolder);
    Attr(node, 'fileName', OutputBase);

    if AStream <> nil then
      WriteXMLFile(doc, AStream)
    else
      WriteXMLFile(doc, AFileName);
  finally
    doc.Free;
  end;
end;

procedure TStrataConfig.SaveToXML(const AFileName: String);
begin
  WriteXML(nil, AFileName);
end;

// The same document as a string
function TStrataConfig.HasParticleCut: Boolean;
var
  i: Integer;
begin
  Result := True;
  for i := 0 to High(ParticleCut) do
    if ParticleCutUnit[i] <> '' then Exit;
  Result := False;
end;

function TStrataConfig.ToText: String;
var
  stream: TStringStream;
begin
  stream := TStringStream.Create('');
  try
    WriteXML(stream, '');
    Result := stream.DataString;
  finally
    stream.Free;
  end;
end;

procedure TStrataConfig.LoadFromXML(const AFileName: String);
var
  doc: TXMLDocument;
  root: TDOMElement;
  node, child, part: TDOMNode;
  i, p: Integer;
  stage: TStrataStage;
  name_: String;

  function Get(AElem: TDOMElement; const AName, ADefault: String): String;
  var
    w: WideString;
  begin
    w := AElem.GetAttribute(UTF8Decode(AName));
    if w = '' then Result := ADefault else Result := UTF8Encode(w);
  end;

  function GetNum(AElem: TDOMElement; const AName: String; ADefault: Double): Double;
  begin
    Result := StrataTextToNum(Get(AElem, AName, ''), ADefault);
  end;

  function GetInt(AElem: TDOMElement; const AName: String; ADefault: Int64): Int64;
  begin
    Result := StrToInt64Def(Get(AElem, AName, ''), ADefault);
  end;

  // The optional crystal of a layer, with its profile of displaced atoms
  procedure ReadCrystal(ALayer: TDOMElement; var ADef: TStrataLayerDef);
  var
    n, d: TDOMNode;
    k: Integer;
  begin
    ADef.Crystal := '';
    ADef.Axis[0] := 0;
    ADef.Axis[1] := 0;
    ADef.Axis[2] := 1;
    ADef.Tilt := 0;
    ADef.Azimuth := 0;
    SetLength(ADef.Defects, 0);
    n := ALayer.FirstChild;
    while n <> nil do
    begin
      if (n.NodeType = ELEMENT_NODE) and (n.NodeName = 'crystal') then
      begin
        ADef.Crystal := Get(TDOMElement(n), 'name', '');
        ADef.Axis[0] := GetInt(TDOMElement(n), 'u', 0);
        ADef.Axis[1] := GetInt(TDOMElement(n), 'v', 0);
        ADef.Axis[2] := GetInt(TDOMElement(n), 'w', 1);
        ADef.Tilt := GetNum(TDOMElement(n), 'tilt', 0);
        ADef.Azimuth := GetNum(TDOMElement(n), 'azimuth', 0);
        d := n.FirstChild;
        while d <> nil do
        begin
          if (d.NodeType = ELEMENT_NODE) and (d.NodeName = 'defect') then
          begin
            k := Length(ADef.Defects);
            SetLength(ADef.Defects, k + 1);
            ADef.Defects[k].Depth := GetNum(TDOMElement(d), 'depth', 0);
            ADef.Defects[k].Fraction := GetNum(TDOMElement(d), 'fraction', 0);
          end;
          d := d.NextSibling;
        end;
      end;
      n := n.NextSibling;
    end;
  end;

  function Section(const AName: String): TDOMElement;
  var
    n: TDOMNode;
  begin
    Result := nil;
    n := root.FirstChild;
    while n <> nil do
    begin
      if (n.NodeType = ELEMENT_NODE) and (n.NodeName = UTF8Decode(AName)) then
        Exit(TDOMElement(n));
      n := n.NextSibling;
    end;
  end;

begin
  doc := nil;
  ReadXMLFile(doc, AFileName);
  try
    root := doc.DocumentElement;
    if (root = nil) or (root.NodeName <> 'strata-configuration') then
      raise Exception.Create(ExtractFileName(AFileName) + ' is not a Strata configuration file');

    Clear;

    node := Section('engine');
    if node <> nil then
      Threads := GetInt(TDOMElement(node), 'threads', Threads);

    node := Section('geometry');
    if node <> nil then
    begin
      SizeYZ := GetNum(TDOMElement(node), 'transverseSize', SizeYZ);
      Temperature := GetNum(TDOMElement(node), 'temperature', Temperature);
      SizeUnit := Get(TDOMElement(node), 'transverseSizeUnit', SizeUnit);
      WorldMaterial := Get(TDOMElement(node), 'worldMaterial', WorldMaterial);
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'layer') then
        begin
          i := Length(Layers);
          SetLength(Layers, i + 1);
          Layers[i].Thickness := GetNum(TDOMElement(child), 'thickness', 0);
          Layers[i].Units := Get(TDOMElement(child), 'unit', 'um');
          Layers[i].Material := Get(TDOMElement(child), 'material', '');
          Layers[i].Density := GetNum(TDOMElement(child), 'density', 0);
          Layers[i].DensityUnit :=
            Get(TDOMElement(child), 'densityUnit', 'g/cm3');
          ReadCrystal(TDOMElement(child), Layers[i]);
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('materials');
    if node <> nil then
    begin
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'material') then
        begin
          i := AddMaterial;
          Materials[i].Name := Get(TDOMElement(child), 'name', '');
          Materials[i].Density := GetNum(TDOMElement(child), 'density', 1);
          Materials[i].DensityUnit := Get(TDOMElement(child), 'densityUnit', 'g/cm3');
          Materials[i].ByAtoms :=
            SameText(Get(TDOMElement(child), 'composition', ''), 'atoms');
          part := child.FirstChild;
          while part <> nil do
          begin
            if (part.NodeType = ELEMENT_NODE)
               and (part.NodeName = 'constituent') then
            begin
              p := Length(Materials[i].Parts);
              SetLength(Materials[i].Parts, p + 1);
              Materials[i].Parts[p].Kind :=
                Get(TDOMElement(part), 'kind', 'material');
              Materials[i].Parts[p].Name := Get(TDOMElement(part), 'name', '');
              // Earlier versions stored a picked element as G4_Si, which Geant4 refuses
              if SameText(Materials[i].Parts[p].Kind, 'element')
                 and (Copy(Materials[i].Parts[p].Name, 1, 3) = 'G4_')
                 and (Length(Materials[i].Parts[p].Name) <= 5) then
                Delete(Materials[i].Parts[p].Name, 1, 3);
              Materials[i].Parts[p].Amount :=
                GetNum(TDOMElement(part), 'amount', 0);
            end;
            part := part.NextSibling;
          end;
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('voxels');
    if node <> nil then
    begin
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'voxel') then
        begin
          i := AddVoxel;
          Voxels[i].SizeX := GetNum(TDOMElement(child), 'sizeX', 0);
          Voxels[i].SizeY := GetNum(TDOMElement(child), 'sizeY', 0);
          Voxels[i].SizeZ := GetNum(TDOMElement(child), 'sizeZ', 0);
          Voxels[i].SizeUnit := Get(TDOMElement(child), 'sizeUnit', 'um');
          Voxels[i].PosX := GetNum(TDOMElement(child), 'posX', 0);
          Voxels[i].PosY := GetNum(TDOMElement(child), 'posY', 0);
          Voxels[i].PosZ := GetNum(TDOMElement(child), 'posZ', 0);
          Voxels[i].PosUnit := Get(TDOMElement(child), 'posUnit', 'um');
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('tracks');
    if node <> nil then
    begin
      SavePrimaries := SameText(Get(TDOMElement(node), 'primaries', 'no'), 'yes');
      SaveCascades := SameText(Get(TDOMElement(node), 'cascades', 'no'), 'yes');
      PrimariesName := Get(TDOMElement(node), 'primariesFile', PrimariesName);
      CascadesName := Get(TDOMElement(node), 'cascadesFile', CascadesName);
    end;

    node := Section('random');
    if node <> nil then
    begin
      RandomEngine := Get(TDOMElement(node), 'engine', RandomEngine);
      RandomRandomize :=
        not SameText(Get(TDOMElement(node), 'seeding', 'perRun'), 'fixed');
      RandomSeed1 := GetInt(TDOMElement(node), 'seed1', RandomSeed1);
      RandomSeed2 := GetInt(TDOMElement(node), 'seed2', RandomSeed2);
    end;

    node := Section('field');
    if node <> nil then
    begin
      FieldOn := True;
      FieldBx := GetNum(TDOMElement(node), 'bx', FieldBx);
      FieldBy := GetNum(TDOMElement(node), 'by', FieldBy);
      FieldBz := GetNum(TDOMElement(node), 'bz', FieldBz);
      FieldUnit := Get(TDOMElement(node), 'unit', FieldUnit);
      FieldMinStep := GetNum(TDOMElement(node), 'minStep', FieldMinStep);
      FieldMinStepUnit := Get(TDOMElement(node), 'minStepUnit', FieldMinStepUnit);
      FieldStepper := GetInt(TDOMElement(node), 'stepper', FieldStepper);
    end;

    node := Section('efield');
    if node <> nil then
    begin
      EFieldOn := True;
      EFieldEx := GetNum(TDOMElement(node), 'ex', EFieldEx);
      EFieldEy := GetNum(TDOMElement(node), 'ey', EFieldEy);
      EFieldEz := GetNum(TDOMElement(node), 'ez', EFieldEz);
      EFieldUnit := Get(TDOMElement(node), 'unit', EFieldUnit);
      EFieldMinStep := GetNum(TDOMElement(node), 'minStep', EFieldMinStep);
      EFieldMinStepUnit := Get(TDOMElement(node), 'minStepUnit', EFieldMinStepUnit);
      EFieldStepper := GetInt(TDOMElement(node), 'stepper', EFieldStepper);
    end;

    node := Section('rbs');
    if node <> nil then
    begin
      RBSOn := SameText(Get(TDOMElement(node), 'enabled', 'yes'), 'yes');
      RBSAngle := GetNum(TDOMElement(node), 'angle', RBSAngle);
      RBSSolidAngle := GetNum(TDOMElement(node), 'solidAngle', RBSSolidAngle);
      RBSSolidAngleUnit := Get(TDOMElement(node), 'solidAngleUnit', RBSSolidAngleUnit);
      RBSResolution := GetNum(TDOMElement(node), 'resolution', RBSResolution);
      RBSResolutionUnit := Get(TDOMElement(node), 'resolutionUnit', RBSResolutionUnit);
      RBSTilt := GetNum(TDOMElement(node), 'tilt', RBSTilt);
      // Files from before the choice existed: a tilt of zero was one not set
      if Get(TDOMElement(node), 'tiltFollowsBeam', '') = '' then
        RBSTiltFollowsBeam := RBSTilt = 0
      else
        RBSTiltFollowsBeam := SameText(Get(TDOMElement(node), 'tiltFollowsBeam', ''), 'yes');
      RBSScreening := SameText(Get(TDOMElement(node), 'screening', 'yes'), 'yes');
      RBSGeometry := Get(TDOMElement(node), 'geometry', RBSGeometry);
      RBSResolutionSlope := GetNum(TDOMElement(node), 'resolutionSlope', RBSResolutionSlope);
      RBSStraggling := SameText(Get(TDOMElement(node), 'straggling', 'yes'), 'yes');
      RBSIsotopes := SameText(Get(TDOMElement(node), 'isotopes', 'yes'), 'yes');
      RBSDeadMaterial := Get(TDOMElement(node), 'deadLayer', '');
      RBSDeadThickness := GetNum(TDOMElement(node), 'deadLayerThickness', RBSDeadThickness);
      RBSDeadThicknessUnit := Get(TDOMElement(node), 'deadLayerUnit', RBSDeadThicknessUnit);
      SetLength(RBSTables, 0);
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child is TDOMElement) and (child.NodeName = 'crossSection') then
        begin
          SetLength(RBSTables, Length(RBSTables) + 1);
          RBSTables[High(RBSTables)].FileName := Get(TDOMElement(child), 'file', '');
          RBSTables[High(RBSTables)].Target := Get(TDOMElement(child), 'target', '');
        end
        else if (child is TDOMElement) and (child.NodeName = 'comparison') then
        begin
          RBSMeasuredFile := Get(TDOMElement(child), 'file', '');
          RBSMeasuredColumn := GetInt(TDOMElement(child), 'column', RBSMeasuredColumn);
          RBSCalOffset := GetNum(TDOMElement(child), 'offset', RBSCalOffset);
          RBSCalGain := GetNum(TDOMElement(child), 'gain', RBSCalGain);
          RBSCharge := GetNum(TDOMElement(child), 'charge', RBSCharge);
          RBSChargeState := GetInt(TDOMElement(child), 'chargeState', RBSChargeState);
          RBSFitFrom := GetInt(TDOMElement(child), 'from', RBSFitFrom);
          RBSFitTo := GetInt(TDOMElement(child), 'to', RBSFitTo);
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('damage');
    if node <> nil then
    begin
      DamageOn := SameText(Get(TDOMElement(node), 'enabled', 'yes'), 'yes');
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'material') then
        begin
          i := DamageFor(Get(TDOMElement(child), 'name', ''));
          if i >= 0 then
          begin
            Damage[i].Ed := GetNum(TDOMElement(child), 'ed', 0);
            Damage[i].EdUnit := StrataEdUnit(Get(TDOMElement(child), 'edUnit', 'eV'));
            Damage[i].HasArc := TDOMElement(child).hasAttribute('b');
            Damage[i].ArcB := GetNum(TDOMElement(child), 'b', 0);
            Damage[i].ArcC := GetNum(TDOMElement(child), 'c', 1);
          end;
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('deexcitation');
    if node <> nil then
    begin
      EmFluo := SameText(Get(TDOMElement(node), 'fluo', 'no'), 'yes');
      EmAuger := SameText(Get(TDOMElement(node), 'auger', 'no'), 'yes');
      EmAugerCascade := SameText(Get(TDOMElement(node), 'augerCascade', 'no'), 'yes');
      EmPixe := SameText(Get(TDOMElement(node), 'pixe', 'no'), 'yes');
      EmDeexIgnoreCut := SameText(Get(TDOMElement(node), 'ignoreCut', 'no'), 'yes');
    end;

    node := Section('tracking');
    if node <> nil then
    begin
      CutOn := Get(TDOMElement(node), 'cut', '') <> '';
      if CutOn then
      begin
        Cut := GetNum(TDOMElement(node), 'cut', Cut);
        CutUnit := Get(TDOMElement(node), 'cutUnit', CutUnit);
      end;
      for i := 0 to High(ParticleCut) do
        if Get(TDOMElement(node), 'cut_' + XmlName(kCutParticles[i]), '') <> '' then
        begin
          ParticleCut[i] := GetNum(TDOMElement(node), 'cut_' + XmlName(kCutParticles[i]), 0);
          ParticleCutUnit[i] := Get(TDOMElement(node),
            'cutUnit_' + XmlName(kCutParticles[i]), 'mm');
        end;
      StepMaxOn := Get(TDOMElement(node), 'stepMax', '') <> '';
      if StepMaxOn then
      begin
        StepMax := GetNum(TDOMElement(node), 'stepMax', StepMax);
        StepMaxUnit := Get(TDOMElement(node), 'stepMaxUnit', StepMaxUnit);
      end;
      KillSecondaries := GetInt(TDOMElement(node), 'killSecondaries', 0);
    end;

    node := Section('beam');
    if node <> nil then
    begin
      Particle := Get(TDOMElement(node), 'particle', Particle);
      Energy := GetNum(TDOMElement(node), 'energy', Energy);
      EnergyUnit := Get(TDOMElement(node), 'energyUnit', EnergyUnit);
      BeamRadius := GetNum(TDOMElement(node), 'radius', BeamRadius);
      BeamAngle := GetNum(TDOMElement(node), 'angle', BeamAngle);
      Events := GetInt(TDOMElement(node), 'events', Events);
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'ion') then
        begin
          IonZ := GetInt(TDOMElement(child), 'z', IonZ);
          IonA := GetInt(TDOMElement(child), 'a', IonA);
          IonQ := GetInt(TDOMElement(child), 'charge', IonQ);
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('physics');
    if node <> nil then
    begin
      PhysicsList := Get(TDOMElement(node), 'list', PhysicsList);
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'optional') then
          OptionalPhysics.Add(Get(TDOMElement(child), 'name', ''));
        child := child.NextSibling;
      end;
    end;

    // There is one element per stage, so they are walked rather than
    // looked up by name
    child := root.FirstChild;
    while child <> nil do
    begin
      if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'commands') then
      begin
        name_ := Get(TDOMElement(child), 'stage', '');
        for stage := Low(TStrataStage) to High(TStrataStage) do
          // A file from before the start box calls it 'geometry'
          if (name_ = StrataStageName[stage]) or ((stage = stStart) and (name_ = 'geometry')) then
            Commands[stage].Text := UTF8Encode(child.TextContent);
      end;
      child := child.NextSibling;
    end;

    node := Section('spectra');
    if node <> nil then
    begin
      child := node.FirstChild;
      while child <> nil do
      begin
        if (child.NodeType = ELEMENT_NODE) and (child.NodeName = 'spectrum') then
        begin
          i := AddSpectrum;
          Spectra[i].Id := GetInt(TDOMElement(child), 'id', 0);
          Spectra[i].Bins := GetInt(TDOMElement(child), 'bins', 100);
          Spectra[i].Min := GetNum(TDOMElement(child), 'min', 0);
          Spectra[i].Max := GetNum(TDOMElement(child), 'max', 1);
          Spectra[i].Units := Get(TDOMElement(child), 'unit', '');
          Spectra[i].Fcn := Get(TDOMElement(child), 'fcn', '');
        end;
        child := child.NextSibling;
      end;
    end;

    node := Section('output');
    if node <> nil then
    begin
      OutputFolder := Get(TDOMElement(node), 'folder', '');
      OutputBase := Get(TDOMElement(node), 'fileName', 'strata');
    end;
    NormaliseUnits;
  finally
    doc.Free;
  end;
end;

procedure TStrataConfig.NormaliseUnits;
var
  i: Integer;

  function Scale(AQuantity: TStrataQuantity; var AUnit: String): Double;
  begin
    Result := 1;
    if AUnit <> '' then AUnit := StrataMacroUnit(AQuantity, AUnit, '', Result);
  end;

  procedure Fix(AQuantity: TStrataQuantity; var AValue: Double; var AUnit: String);
  begin
    AValue := AValue*Scale(AQuantity, AUnit);
  end;

  procedure FixThree(AQuantity: TStrataQuantity; var AX, AY, AZ: Double; var AUnit: String);
  var
    f: Double;
  begin
    f := Scale(AQuantity, AUnit);
    AX := AX*f;
    AY := AY*f;
    AZ := AZ*f;
  end;

begin
  Fix(sqLength, SizeYZ, SizeUnit);
  for i := 0 to High(Layers) do
  begin
    Fix(sqLength, Layers[i].Thickness, Layers[i].Units);
    Fix(sqDensity, Layers[i].Density, Layers[i].DensityUnit);
  end;
  for i := 0 to High(Voxels) do
  begin
    FixThree(sqLength, Voxels[i].SizeX, Voxels[i].SizeY, Voxels[i].SizeZ, Voxels[i].SizeUnit);
    FixThree(sqLength, Voxels[i].PosX, Voxels[i].PosY, Voxels[i].PosZ, Voxels[i].PosUnit);
  end;
  for i := 0 to High(Materials) do
    Fix(sqDensity, Materials[i].Density, Materials[i].DensityUnit);
  FixThree(sqField, FieldBx, FieldBy, FieldBz, FieldUnit);
  Fix(sqLength, FieldMinStep, FieldMinStepUnit);
  FixThree(sqEField, EFieldEx, EFieldEy, EFieldEz, EFieldUnit);
  Fix(sqLength, EFieldMinStep, EFieldMinStepUnit);
  Fix(sqLength, Cut, CutUnit);
  for i := 0 to High(ParticleCut) do
    Fix(sqLength, ParticleCut[i], ParticleCutUnit[i]);
  Fix(sqLength, StepMax, StepMaxUnit);
  Fix(sqSolidAngle, RBSSolidAngle, RBSSolidAngleUnit);
  Fix(sqEnergy, RBSResolution, RBSResolutionUnit);
  Fix(sqLength, RBSDeadThickness, RBSDeadThicknessUnit);
  Fix(sqEnergy, Energy, EnergyUnit);
end;

{------------------------------------------------------------------------------
  Macro
------------------------------------------------------------------------------}

function TStrataConfig.DamageFor(const AMaterial: String): Integer;
begin
  if AMaterial = '' then Exit(-1);
  for Result := 0 to High(Damage) do
    if Damage[Result].Material = AMaterial then Exit;
  Result := Length(Damage);
  SetLength(Damage, Result + 1);
  Damage[Result].Material := AMaterial;
  Damage[Result].Ed := 0;
  Damage[Result].EdUnit := 'eV';
  Damage[Result].HasArc := False;
  Damage[Result].ArcB := 0;
  Damage[Result].ArcC := 1;
end;

procedure TStrataConfig.StageCommands(ALines: TStrings; AStage: TStrataStage);
var
  i: Integer;
  line: String;
  wrote: Boolean;
begin
  wrote := False;
  for i := 0 to Commands[AStage].Count - 1 do
  begin
    line := Trim(Commands[AStage][i]);
    if line = '' then Continue;
    if not wrote then
    begin
      ALines.Add(Format('# --- %s (typed in the Options tab) ---',
                        [LowerCase(StrataStageCaption[AStage])]));
      wrote := True;
    end;
    ALines.Add(line);
  end;
  if wrote then ALines.Add('');
end;

procedure TStrataConfig.SaveToMacro(const AFileName: String;
  AWithBeamOn: Boolean);
var
  lines: TStringList;
  i: Integer;

  // A layer's crystal, its orientation and its displaced atoms
  procedure AddCrystalLines(AIndex: Integer);
  var
    j: Integer;
  begin
    with Layers[AIndex] do
    begin
      if Crystal = '' then Exit;
      lines.Add(Format('/strata/geometry/crystal %d %s %d %d %d', [AIndex, Crystal, Axis[0], Axis[1], Axis[2]]));
      if (Tilt <> 0) or (Azimuth <> 0) then
        lines.Add(Format('/strata/geometry/crystalOrientation %d %s %s deg',
                         [AIndex, StrataNumToText(Tilt), StrataNumToText(Azimuth)]));
      for j := 0 to High(Defects) do
        lines.Add(Format('/strata/geometry/crystalDefect %d %s %s nm',
                         [AIndex, StrataNumToText(Defects[j].Depth), StrataNumToText(Defects[j].Fraction)]));
    end;
  end;
begin
  lines := TStringList.Create;
  try
    lines.Add('#==============================================================================');
    lines.Add('# Strata configuration, written by the graphical front end on ' + FormatDateTime('yyyy-mm-dd hh:nn', Now));
    lines.Add('#');
    lines.Add('# Run it with:  Strata ' + ExtractFileName(AFileName));
    lines.Add('#==============================================================================');
    lines.Add('');
    lines.Add('/control/verbose 1');
    lines.Add('/run/verbose 0');
    lines.Add(Format('/run/numberOfThreads %d', [Threads]));
    lines.Add('');

    StageCommands(lines, stStart);

    if Length(Materials) > 0 then
    begin
      lines.Add('# --- materials ---');
      MaterialCommands(lines);
      lines.Add('');
    end;

    lines.Add('# --- geometry ---');
    // Every length is written in the unit it was kept in
    lines.Add(Format('/strata/geometry/setSizeYZ %s %s', [StrataNumToText(SizeYZ), StrataG4UnitSpelling(SizeUnit)]));
    // Only when it is not what Geant4 builds materials at anyway, so that
    // an ordinary configuration does not carry a line that changes nothing
    if Abs(Temperature - 293.15) > 1e-9 then
      lines.Add(Format('/strata/geometry/setTemperature %s kelvin',
                       [StrataNumToText(Temperature)]));
    if WorldMaterial <> '' then
      lines.Add('/strata/geometry/setWorldMat ' + WorldMaterial);
    lines.Add(Format('/strata/geometry/layerNumber %d', [Length(Layers)]));
    for i := 0 to High(Layers) do
    begin
      lines.Add(Format('/strata/geometry/layerThickness %d %s %s',
                       [i, StrataNumToText(Layers[i].Thickness),
                       StrataG4UnitSpelling(Layers[i].Units)]));
      if Layers[i].Material <> '' then
        if Layers[i].Density > 0 then
          lines.Add(Format('/strata/geometry/layerMaterial %d %s %s %s',
                           [i, Layers[i].Material, StrataNumToText(Layers[i].Density),
                           StrataG4UnitSpelling(Layers[i].DensityUnit)]))
        else
          lines.Add(Format('/strata/geometry/layerMaterial %d %s', [i, Layers[i].Material]));
      AddCrystalLines(i);
    end;
    lines.Add('');

    if Length(Voxels) > 0 then
    begin
      lines.Add('# --- test volumes where the dose is scored ---');
      lines.Add(Format('/strata/geometry/voxelNumber %d', [Length(Voxels)]));
      for i := 0 to High(Voxels) do
      begin
        lines.Add(Format('/strata/geometry/voxelDefinition %d %s %s %s %s',
                         [i, StrataNumToText(Voxels[i].SizeX), StrataNumToText(Voxels[i].SizeY),
                         StrataNumToText(Voxels[i].SizeZ), StrataG4UnitSpelling(Voxels[i].SizeUnit)]));
        lines.Add(Format('/strata/geometry/voxelPosition %d %s %s %s %s',
                         [i, StrataNumToText(Voxels[i].PosX), StrataNumToText(Voxels[i].PosY),
                         StrataNumToText(Voxels[i].PosZ), StrataG4UnitSpelling(Voxels[i].PosUnit)]));
      end;
      lines.Add('');
    end;

    if SavePrimaries or SaveCascades then
    begin
      lines.Add('# --- per-step track listings (one worker thread) ---');
      if PrimariesName <> '' then
        lines.Add('/strata/files/setPrimariesName ' + PrimariesName);
      if CascadesName <> '' then
        lines.Add('/strata/files/setCascadesName ' + CascadesName);
      if SavePrimaries then lines.Add('/strata/files/savePrimaries true');
      if SaveCascades then lines.Add('/strata/files/saveCascades true');
      lines.Add('');
    end;

    lines.Add('# --- random numbers ---');
    lines.Add('/strata/random/engine ' + RandomEngine);
    if RandomRandomize then
      lines.Add('/strata/random/randomize true')
    else
      lines.Add(Format('/strata/random/seeds %d %d',
        [RandomSeed1, RandomSeed2]));
    lines.Add('');

    lines.Add('# --- physics ---');
    if PhysicsList <> '' then
      lines.Add('/strata/physics/addPhysics ' + PhysicsList);
    for i := 0 to OptionalPhysics.Count - 1 do
      lines.Add('/strata/physics/addPhysics ' + OptionalPhysics[i]);
    lines.Add('');

    // The physics tables are built by /run/initialize, and these are not read after it
    if EmFluo or EmAuger or EmAugerCascade or EmPixe or EmDeexIgnoreCut then
    begin
      lines.Add('# --- atomic de-excitation ---');
      if EmFluo then lines.Add('/process/em/fluo true');
      if EmAuger then lines.Add('/process/em/auger true');
      if EmAugerCascade then lines.Add('/process/em/augerCascade true');
      if EmPixe then lines.Add('/process/em/pixe true');
      if EmDeexIgnoreCut then lines.Add('/process/em/deexcitationIgnoreCut true');
      lines.Add('');
    end;

    StageCommands(lines, stPreInit);

    lines.Add('/run/initialize');
    lines.Add('');

    // After initialize: /strata/BField/ is only available in Idle
    if FieldOn then
    begin
      lines.Add('# --- magnetic field ---');
      if FieldStepper <> 17 then
        lines.Add(Format('/strata/BField/setStepperType %d', [FieldStepper]));
      lines.Add(Format('/strata/BField/setMinStep %s %s',
                       [StrataNumToText(FieldMinStep), StrataG4UnitSpelling(FieldMinStepUnit)]));
      lines.Add(Format('/strata/BField/setValue %s %s %s %s',
                       [StrataNumToText(FieldBx), StrataNumToText(FieldBy),
                       StrataNumToText(FieldBz), StrataG4UnitSpelling(FieldUnit)]));
      lines.Add('/strata/BField/update');
      lines.Add('');
    end;

    // Only one of the two
    if EFieldOn and (not FieldOn) then
    begin
      lines.Add('# --- electric field ---');
      if EFieldStepper <> 4 then
        lines.Add(Format('/strata/EField/setStepperType %d', [EFieldStepper]));
      lines.Add(Format('/strata/EField/setMinStep %s %s',
                       [StrataNumToText(EFieldMinStep), StrataG4UnitSpelling(EFieldMinStepUnit)]));
      lines.Add(Format('/strata/EField/setValue %s %s %s %s',
                       [StrataNumToText(EFieldEx), StrataNumToText(EFieldEy),
                       StrataNumToText(EFieldEz), StrataG4UnitSpelling(EFieldUnit)]));
      lines.Add('/strata/EField/update');
      lines.Add('');
    end;

    if CutOn or HasParticleCut then
    begin
      lines.Add('# --- production cuts ---');
      if CutOn then
        lines.Add(Format('/run/setCut %s %s',
                         [StrataNumToText(Cut), StrataG4UnitSpelling(CutUnit)]));
      for i := 0 to High(ParticleCut) do
        if ParticleCutUnit[i] <> '' then
          lines.Add(Format('/run/setCutForAGivenParticle %s %s %s',
                           [kCutParticles[i], StrataNumToText(ParticleCut[i]),
                           StrataG4UnitSpelling(ParticleCutUnit[i])]));
      lines.Add('');
    end;

    if RBSOn then
    begin
      lines.Add('# --- Rutherford backscattering ---');
      lines.Add('/strata/rbs/enable true');
      lines.Add(Format('/strata/rbs/angle %s deg', [StrataNumToText(RBSAngle)]));
      lines.Add(Format('/strata/rbs/solidAngle %s %s',
                       [StrataNumToText(RBSSolidAngle), RBSSolidAngleUnit]));
      lines.Add(Format('/strata/rbs/resolution %s %s',
                       [StrataNumToText(RBSResolution), StrataG4UnitSpelling(RBSResolutionUnit)]));
      if not RBSTiltFollowsBeam then
        lines.Add(Format('/strata/rbs/tilt %s deg', [StrataNumToText(RBSTilt)]));
      if not RBSScreening then lines.Add('/strata/rbs/screening false');
      if SameText(RBSGeometry, 'Cornell') then lines.Add('/strata/rbs/geometry Cornell');
      if RBSResolutionSlope <> 0 then
        lines.Add('/strata/rbs/resolutionSlope ' + StrataNumToText(RBSResolutionSlope));
      if not RBSStraggling then lines.Add('/strata/rbs/straggling false');
      if not RBSIsotopes then lines.Add('/strata/rbs/isotopes false');
      if (RBSDeadMaterial <> '') and (RBSDeadThickness > 0) then
        lines.Add(Format('/strata/rbs/deadLayer %s %s %s', [RBSDeadMaterial,
                  StrataNumToText(RBSDeadThickness), StrataG4UnitSpelling(RBSDeadThicknessUnit)]));
      for i := 0 to High(RBSTables) do
        lines.Add(Trim('/strata/rbs/crossSection/load ' + StrataQuotedPath(RBSTables[i].FileName)
                       + ' ' + RBSTables[i].Target));
      lines.Add('');
    end;

    if DamageOn or (Length(Damage) > 0) then
    begin
      lines.Add('# --- displacement damage ---');
      for i := 0 to High(Damage) do
      begin
        if Damage[i].Ed > 0 then
          lines.Add(Format('/strata/damage/setEd %s %s %s',
                           [Damage[i].Material, StrataNumToText(StrataEdInUnit(Damage[i].Ed, Damage[i].EdUnit)),
                            StrataEdUnit(Damage[i].EdUnit)]));
        if Damage[i].HasArc then
          lines.Add(Format('/strata/damage/setArc %s %s %s',
                           [Damage[i].Material, StrataNumToText(Damage[i].ArcB),
                            StrataNumToText(Damage[i].ArcC)]));
      end;
      if DamageOn then lines.Add('/strata/damage/enable true');
      lines.Add('');
    end;

    // These two need their messengers, which do not exist until the kernel
    // is built, so they go after /run/initialize rather than before it
    if StepMaxOn or (KillSecondaries <> 0) then
    begin
      lines.Add('# --- tracking ---');
      if StepMaxOn then
        lines.Add(Format('/strata/stepMax %s %s',
                         [StrataNumToText(StepMax), StrataG4UnitSpelling(StepMaxUnit)]));
      if KillSecondaries <> 0 then
        lines.Add(Format('/strata/stack/killSecondaries %d', [KillSecondaries]));
      lines.Add('');
    end;

    StageCommands(lines, stBeam);

    lines.Add('# --- beam ---');
    if SameText(Particle, 'ion') then
    begin
      lines.Add('/gun/particle ion');
      lines.Add(Format('/gun/ion %d %d %d', [IonZ, IonA, IonQ]));
    end
    else if Particle <> '' then
      lines.Add('/gun/particle ' + Particle);
    lines.Add(Format('/gun/energy %s %s', [StrataNumToText(Energy), StrataG4UnitSpelling(EnergyUnit)]));
    // The radius is kept in the reference unit
    if BeamRadius > 0 then
      lines.Add(Format('/strata/gun/rndBeam %s %s', [StrataNumToText(BeamRadius), StrataReferenceUnit(sqLength)]));
    if BeamAngle <> 0 then
      lines.Add(Format('/strata/gun/angle %s deg', [StrataNumToText(BeamAngle)]));
    lines.Add('');

    lines.Add('# --- output ---');
    if OutputFolder <> '' then
      lines.Add('/analysis/setFileName '
        + IncludeTrailingPathDelimiter(OutputFolder) + OutputBase)
    else
      lines.Add('/analysis/setFileName ' + OutputBase);

    if Length(Spectra) > 0 then
    begin
      lines.Add('');
      lines.Add('# --- spectra ---');
      for i := 0 to High(Spectra) do
        lines.Add(StrataSpectrumCommand(Spectra[i]));
    end;

    if (Commands[stRun].Count > 0) or AWithBeamOn then lines.Add('');
    StageCommands(lines, stRun);

    if AWithBeamOn then
      lines.Add(Format('/run/beamOn %d', [Events]));
    lines.SaveToFile(AFileName);
  finally
    lines.Free;
  end;
end;

function StrataSpectrumCommand(const ASpectrum: TStrataSpectrumDef): String;
begin
  Result := Format('/analysis/h1/set %d %d %s %s',
                   [ASpectrum.Id, ASpectrum.Bins,
                    StrataNumToText(ASpectrum.Min), StrataNumToText(ASpectrum.Max)]);
  if ASpectrum.Units <> '' then
    Result := Result + ' ' + StrataG4UnitSpelling(ASpectrum.Units)
  else if ASpectrum.Fcn <> '' then
    Result := Result + ' none';
  if ASpectrum.Fcn <> '' then
    Result := Result + ' ' + ASpectrum.Fcn;
end;

// The names of /strata/physics/addPhysics that add to a list and are not one
function IsPhysicsComponent(const AName: String): Boolean;
const
  kComponents: array[0..14] of String = ('rad_decay', 'binary_cascade',
    'extra_physics', 'elastic', 'elastic_hp', 'elastic_hpt', 'DElastic',
    'HElastic', 'binary', 'binary_ion', 'gamma_nuc', 'stopping', 'qgsp_bic',
    'qgsp_bic_hp', 'neutron_tracking');
var
  name: String;
begin
  Result := False;
  for name in kComponents do
    if name = AName then Exit(True);
end;

function TStrataConfig.LoadFromMacro(const AFileName: String; AUnknown: TStrings): Integer;
var
  lines, w: TStringList;
  i, idx, p, physicsSeen, matIdx, partIdx, k: Integer;
  f: Double;
  line, code, cmd, u: String;
  openMaterial, setupSeen: Boolean;
  stage, lineStage: TStrataStage;

  // The value of word AIndex, and its unit from word AUnitIndex
  function Quantity(AIndex, AUnitIndex: Integer; AQuantity: TStrataQuantity;
    const ADefaultUnit: String; ADefault: Double; out AUnit: String): Double;
  var
    scale: Double;
  begin
    AUnit := StrataMacroUnit(AQuantity, WordAt(w, AUnitIndex), ADefaultUnit, scale);
    Result := StrataTextToNum(WordAt(w, AIndex), ADefault)*scale;
  end;

  // Everything after the command, which is how Geant4 reads a last text argument
  function RestOfLine: String;
  begin
    Result := Trim(Copy(code, Length(cmd) + 1, MaxInt));
    if (Length(Result) >= 2) and (Result[1] = '"') and (Result[Length(Result)] = '"') then
      Result := Copy(Result, 2, Length(Result) - 2);
  end;

begin
  Result := 0;
  physicsSeen := 0;
  matIdx := -1;
  openMaterial := False;
  setupSeen := False;

  stage := stPreInit;

  lines := TStringList.Create;
  w := TStringList.Create;
  try
    lines.LoadFromFile(AFileName);
    StrataJoinContinued(lines);
    Clear;
    SetLength(Layers, 0);
    // What the engine runs with until a macro names a list
    PhysicsList := 'standard_opt0';

    for i := 0 to lines.Count - 1 do
    begin
      line := Trim(lines[i]);
      if (line = '') or (line[1] = '#') then Continue;
      // As in Geant4, a comment starts a word
      code := line;
      p := Pos(' #', StringReplace(code, #9, ' ', [rfReplaceAll]));
      if p > 0 then code := TrimRight(Copy(code, 1, p - 1));
      SplitWords(code, w);
      cmd := WordAt(w, 0);

      // Which stage this line belongs to, and which the ones after it do
      lineStage := stage;
      if cmd = '/run/initialize' then
        stage := stBeam
      else if (stage = stBeam) and ((Copy(cmd, 1, 5) = '/gun/')
                                 or (Copy(cmd, 1, 12) = '/strata/gun/')) then
        stage := stRun;

      if cmd = '/run/numberOfThreads' then
        Threads := StrToIntDef(WordAt(w, 1), Threads)

      else if cmd = '/strata/geometry/setSizeYZ' then
      begin
        SizeYZ := Quantity(1, 2, sqLength, 'mm', SizeYZ, SizeUnit);
      end

      else if cmd = '/strata/geometry/setTemperature' then
        Temperature := StrataTextToNum(WordAt(w, 1), Temperature)

      else if cmd = '/strata/geometry/setWorldMat' then
        WorldMaterial := WordAt(w, 1)

      else if cmd = '/strata/geometry/layerNumber' then
        SetLayerCount(StrToIntDef(WordAt(w, 1), 0))

      else if cmd = '/strata/geometry/layerThickness' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if (idx >= 0) then
        begin
          if idx > High(Layers) then SetLayerCount(idx + 1);
          Layers[idx].Thickness := Quantity(2, 3, sqLength, 'mm', 0, Layers[idx].Units);
        end;
      end

      else if cmd = '/strata/geometry/crystal' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if idx >= 0 then
        begin
          if idx > High(Layers) then SetLayerCount(idx + 1);
          Layers[idx].Crystal := WordAt(w, 2);
          if Layers[idx].Crystal = 'none' then Layers[idx].Crystal := '';
          Layers[idx].Axis[0] := StrToIntDef(WordAt(w, 3), 0);
          Layers[idx].Axis[1] := StrToIntDef(WordAt(w, 4), 0);
          Layers[idx].Axis[2] := StrToIntDef(WordAt(w, 5), 1);
        end;
      end

      else if cmd = '/strata/geometry/crystalOrientation' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if idx >= 0 then
        begin
          if idx > High(Layers) then SetLayerCount(idx + 1);
          Layers[idx].Tilt := AngleInDegrees(StrataTextToNum(WordAt(w, 2), 0), WordAt(w, 4));
          Layers[idx].Azimuth := AngleInDegrees(StrataTextToNum(WordAt(w, 3), 0), WordAt(w, 4));
        end;
      end

      else if cmd = '/strata/geometry/crystalDefect' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if idx >= 0 then
        begin
          if idx > High(Layers) then SetLayerCount(idx + 1);
          k := Length(Layers[idx].Defects);
          SetLength(Layers[idx].Defects, k + 1);
          Layers[idx].Defects[k].Depth := Quantity(2, 4, sqLength, 'nm', 0, u)
                                          *StrataUnitFactor(sqLength, u)/StrataUnitFactor(sqLength, 'nm');
          Layers[idx].Defects[k].Fraction := StrataTextToNum(WordAt(w, 3), 0);
        end;
      end

      else if cmd = '/strata/geometry/crystalDefectClear' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if (idx >= 0) and (idx <= High(Layers)) then SetLength(Layers[idx].Defects, 0);
      end

      else if cmd = '/strata/geometry/layerMaterial' then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if idx >= 0 then
        begin
          if idx > High(Layers) then SetLayerCount(idx + 1);
          Layers[idx].Material := WordAt(w, 2);
          // The density and its unit are optional, and a density of zero
          // means the material's own
          Layers[idx].Density := Quantity(3, 4, sqDensity, 'g/cm3', 0, Layers[idx].DensityUnit);
        end;
      end

      else if cmd = '/strata/geometry/voxelNumber' then
      begin
        SetLength(Voxels, 0);
        for idx := 1 to StrToIntDef(WordAt(w, 1), 0) do AddVoxel;
      end

      else if (cmd = '/strata/geometry/voxelDefinition') or (cmd = '/strata/geometry/voxelPosition') then
      begin
        idx := StrToIntDef(WordAt(w, 1), -1);
        if idx >= 0 then
        begin
          while idx > High(Voxels) do AddVoxel;
          if cmd = '/strata/geometry/voxelDefinition' then
          begin
            Voxels[idx].SizeX := Quantity(2, 5, sqLength, 'mm', 0, Voxels[idx].SizeUnit);
            Voxels[idx].SizeY := Quantity(3, 5, sqLength, 'mm', 0, Voxels[idx].SizeUnit);
            Voxels[idx].SizeZ := Quantity(4, 5, sqLength, 'mm', 0, Voxels[idx].SizeUnit);
          end
          else
          begin
            Voxels[idx].PosX := Quantity(2, 5, sqLength, 'mm', 0, Voxels[idx].PosUnit);
            Voxels[idx].PosY := Quantity(3, 5, sqLength, 'mm', 0, Voxels[idx].PosUnit);
            Voxels[idx].PosZ := Quantity(4, 5, sqLength, 'mm', 0, Voxels[idx].PosUnit);
          end;
        end;
      end

      else if cmd = '/strata/files/savePrimaries' then
        SavePrimaries := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/files/saveCascades' then
        SaveCascades := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/files/setPrimariesName' then
      begin
        if RestOfLine <> '' then PrimariesName := RestOfLine;
      end

      else if cmd = '/strata/files/setCascadesName' then
      begin
        if RestOfLine <> '' then CascadesName := RestOfLine;
      end

      else if cmd = '/strata/random/engine' then
      begin
        if WordAt(w, 1) <> '' then RandomEngine := WordAt(w, 1);
      end

      else if cmd = '/strata/random/randomize' then
        RandomRandomize := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if (cmd = '/strata/random/seeds') or (cmd = '/random/setSeeds') then
      begin
        RandomSeed1 := StrToInt64Def(WordAt(w, 1), RandomSeed1);
        RandomSeed2 := StrToInt64Def(WordAt(w, 2), RandomSeed2);
        RandomRandomize := False;
      end

      else if cmd = '/strata/BField/setValue' then
      begin
        FieldBx := Quantity(1, 4, sqField, 'T', FieldBx, FieldUnit);
        FieldBy := Quantity(2, 4, sqField, 'T', FieldBy, FieldUnit);
        FieldBz := Quantity(3, 4, sqField, 'T', FieldBz, FieldUnit);
        // The engine has one field, the last one given
        FieldOn := (FieldBx <> 0) or (FieldBy <> 0) or (FieldBz <> 0);
        if FieldOn then EFieldOn := False;
      end

      else if cmd = '/strata/BField/setMinStep' then
      begin
        FieldMinStep := Quantity(1, 2, sqLength, 'mm', FieldMinStep, FieldMinStepUnit);
      end

      else if cmd = '/strata/BField/setStepperType' then
        FieldStepper := StrToIntDef(WordAt(w, 1), FieldStepper)

      // The field is already described by the three commands above, so the
      // update that applies them carries nothing to read
      else if (cmd = '/strata/BField/update') or (cmd = '/strata/EField/update') then
        // recognised, nothing to store

      else if cmd = '/strata/EField/setValue' then
      begin
        EFieldEx := Quantity(1, 4, sqEField, 'V/m', EFieldEx, EFieldUnit);
        EFieldEy := Quantity(2, 4, sqEField, 'V/m', EFieldEy, EFieldUnit);
        EFieldEz := Quantity(3, 4, sqEField, 'V/m', EFieldEz, EFieldUnit);
        EFieldOn := (EFieldEx <> 0) or (EFieldEy <> 0) or (EFieldEz <> 0);
        if EFieldOn then FieldOn := False;
      end

      else if cmd = '/strata/EField/setMinStep' then
      begin
        EFieldMinStep := Quantity(1, 2, sqLength, 'mm', EFieldMinStep, EFieldMinStepUnit);
      end

      else if cmd = '/strata/EField/setStepperType' then
        EFieldStepper := StrToIntDef(WordAt(w, 1), EFieldStepper)

      else if cmd = '/process/em/fluo' then
        EmFluo := TrueWord(WordAt(w, 1))

      else if cmd = '/process/em/auger' then
      begin
        // One switch in Geant4: off with either command is off for both
        EmAuger := TrueWord(WordAt(w, 1));
        if not EmAuger then EmAugerCascade := False;
      end

      else if cmd = '/process/em/augerCascade' then
      begin
        EmAugerCascade := TrueWord(WordAt(w, 1));
        if not EmAugerCascade then EmAuger := False;
      end

      else if cmd = '/process/em/pixe' then
        EmPixe := TrueWord(WordAt(w, 1))

      else if cmd = '/process/em/deexcitationIgnoreCut' then
        EmDeexIgnoreCut := TrueWord(WordAt(w, 1))

      else if cmd = '/run/setCut' then
      begin
        CutOn := True;
        Cut := Quantity(1, 2, sqLength, 'mm', Cut, CutUnit);
      end

      else if cmd = '/run/setCutForAGivenParticle' then
      begin
        p := IndexOfCutParticle(WordAt(w, 1));
        if p >= 0 then
        begin
          ParticleCut[p] := Quantity(2, 3, sqLength, 'mm', 0, ParticleCutUnit[p]);
        end;
      end

      else if cmd = '/strata/stepMax' then
      begin
        StepMax := Quantity(1, 2, sqLength, 'mm', StepMax, StepMaxUnit);
        StepMaxOn := StepMax > 0;       // zero removes the limit
      end

      else if cmd = '/strata/stack/killSecondaries' then
        // The parameter is optional and defaults to 1
        if WordAt(w, 1) = '' then KillSecondaries := 1
        else KillSecondaries := StrToIntDef(WordAt(w, 1), 1)

      else if cmd = '/strata/rbs/enable' then
        RBSOn := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/rbs/angle' then
        RBSAngle := AngleInDegrees(StrataTextToNum(WordAt(w, 1), RBSAngle), WordAt(w, 2))

      else if cmd = '/strata/rbs/solidAngle' then
      begin
        RBSSolidAngle := Quantity(1, 2, sqSolidAngle, 'msr', RBSSolidAngle, RBSSolidAngleUnit);
      end

      else if cmd = '/strata/rbs/resolution' then
      begin
        RBSResolution := Quantity(1, 2, sqEnergy, 'keV', RBSResolution, RBSResolutionUnit);
      end

      else if cmd = '/strata/rbs/tilt' then
      begin
        RBSTilt := AngleInDegrees(StrataTextToNum(WordAt(w, 1), RBSTilt), WordAt(w, 2));
        RBSTiltFollowsBeam := False;
      end

      else if cmd = '/strata/rbs/followBeam' then
        RBSTiltFollowsBeam := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/rbs/screening' then
        RBSScreening := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/rbs/geometry' then
      begin
        if SameText(WordAt(w, 1), 'Cornell') then RBSGeometry := 'Cornell' else RBSGeometry := 'IBM';
      end

      else if cmd = '/strata/rbs/resolutionSlope' then
        RBSResolutionSlope := StrataTextToNum(WordAt(w, 1), RBSResolutionSlope)

      else if cmd = '/strata/rbs/straggling' then
        RBSStraggling := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/rbs/isotopes' then
        RBSIsotopes := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if cmd = '/strata/rbs/deadLayer' then
      begin
        RBSDeadMaterial := WordAt(w, 1);
        RBSDeadThickness := Quantity(2, 3, sqLength, 'nm', 0, RBSDeadThicknessUnit);
        if RBSDeadThickness <= 0 then RBSDeadMaterial := '';
      end

      else if cmd = '/strata/rbs/crossSection/load' then
      begin
        SetLength(RBSTables, Length(RBSTables) + 1);
        StrataSplitPathArgument(Trim(Copy(code, Length(cmd) + 1, MaxInt)),
                                RBSTables[High(RBSTables)].FileName,
                                RBSTables[High(RBSTables)].Target);
      end

      else if cmd = '/strata/rbs/crossSection/clear' then
        SetLength(RBSTables, 0)

      else if cmd = '/strata/damage/enable' then
        DamageOn := (WordAt(w, 1) = '') or SameText(WordAt(w, 1), 'true') or (WordAt(w, 1) = '1')

      else if (cmd = '/strata/damage/setEd') and (WordAt(w, 1) <> '') then
      begin
        idx := DamageFor(WordAt(w, 1));
        f := Quantity(2, 3, sqEnergy, 'eV', 0, u);
        Damage[idx].Ed := f*StrataUnitFactor(sqEnergy, u)/StrataUnitFactor(sqEnergy, 'eV');
        Damage[idx].EdUnit := StrataEdUnit(u);
      end

      else if (cmd = '/strata/damage/setArc') and (WordAt(w, 1) <> '') then
      begin
        idx := DamageFor(WordAt(w, 1));
        Damage[idx].HasArc := True;
        Damage[idx].ArcB := StrataTextToNum(WordAt(w, 2), 0);
        Damage[idx].ArcC := StrataTextToNum(WordAt(w, 3), 1);
      end

      else if cmd = '/strata/material/create' then
      begin
        matIdx := AddMaterial;
        openMaterial := True;
        Materials[matIdx].Name := WordAt(w, 1);
        Materials[matIdx].Density := Quantity(2, 3, sqDensity, 'g/cm3', 1, Materials[matIdx].DensityUnit);
      end

      else if (cmd = '/strata/material/addIsotope') and (WordAt(w, 1) <> '') then
      begin
        if openMaterial and (matIdx >= 0) then
        begin
          partIdx := Length(Materials[matIdx].Parts);
          SetLength(Materials[matIdx].Parts, partIdx + 1);
          Materials[matIdx].Parts[partIdx].Kind := 'isotope';
          Materials[matIdx].Parts[partIdx].Name :=
            StrataIsotopeName(WordAt(w, 1), StrToIntDef(WordAt(w, 2), 0));
          Materials[matIdx].Parts[partIdx].Amount := StrataTextToNum(WordAt(w, 3), 0);
        end;
      end

      else if (cmd = '/strata/material/addMaterial')
           or (cmd = '/strata/material/addElement')
           or (cmd = '/strata/material/addElementByAtoms') then
      begin
        if openMaterial and (matIdx >= 0) then
        begin
          partIdx := Length(Materials[matIdx].Parts);
          SetLength(Materials[matIdx].Parts, partIdx + 1);
          if cmd = '/strata/material/addMaterial' then
            Materials[matIdx].Parts[partIdx].Kind := 'material'
          else
            Materials[matIdx].Parts[partIdx].Kind := 'element';
          if cmd = '/strata/material/addElementByAtoms' then
            Materials[matIdx].ByAtoms := True;
          Materials[matIdx].Parts[partIdx].Name := WordAt(w, 1);
          Materials[matIdx].Parts[partIdx].Amount := StrataTextToNum(WordAt(w, 2), 0);
        end;
      end

      else if cmd = '/strata/material/build' then
        openMaterial := False

      else if cmd = '/strata/material/cancel' then
      begin
        if openMaterial and (matIdx = High(Materials)) then
          SetLength(Materials, Length(Materials) - 1);
        openMaterial := False;
      end

      else if cmd = '/strata/physics/addPhysics' then
      begin
        // The window writes the base list first and the optional components
        // after it, so that is how they are read back.  A component before
        // any list goes with the one the engine starts with
        if (physicsSeen = 0) and not IsPhysicsComponent(WordAt(w, 1)) then
          PhysicsList := WordAt(w, 1)
        else
          OptionalPhysics.Add(WordAt(w, 1));
        Inc(physicsSeen);
      end

      else if cmd = '/gun/particle' then
        Particle := WordAt(w, 1)

      else if cmd = '/gun/ion' then
      begin
        Particle := 'ion';
        IonZ := StrToIntDef(WordAt(w, 1), IonZ);
        IonA := StrToIntDef(WordAt(w, 2), IonA);
        if WordAt(w, 3) <> '' then IonQ := StrToIntDef(WordAt(w, 3), IonQ);
      end

      else if cmd = '/gun/energy' then
      begin
        Energy := Quantity(1, 2, sqEnergy, 'GeV', Energy, EnergyUnit);
      end

      else if cmd = '/strata/gun/rndBeam' then
      begin
        // The configuration keeps it in the reference unit
        f := Quantity(1, 2, sqLength, 'mm', 0, u);
        BeamRadius := f*StrataUnitFactor(sqLength, u);
      end

      else if cmd = '/strata/gun/angle' then
        BeamAngle := AngleInDegrees(StrataTextToNum(WordAt(w, 1), BeamAngle), WordAt(w, 2))

      else if cmd = '/analysis/setFileName' then
      begin
        OutputFolder := ExtractFilePath(RestOfLine);
        OutputBase := ExtractFileName(RestOfLine);
        if OutputFolder <> '' then
          OutputFolder := ExcludeTrailingPathDelimiter(OutputFolder);
      end

      else if cmd = '/analysis/h1/set' then
      begin
        idx := AddSpectrum;
        Spectra[idx].Id := StrToIntDef(WordAt(w, 1), 0);
        Spectra[idx].Bins := StrToIntDef(WordAt(w, 2), 100);
        Spectra[idx].Min := StrataTextToNum(WordAt(w, 3), 0);
        Spectra[idx].Max := StrataTextToNum(WordAt(w, 4), 1);
        Spectra[idx].Units := WordAt(w, 5);
        Spectra[idx].Fcn := WordAt(w, 6);
        // Geant4 spells "not given" as none in both places
        if SameText(Spectra[idx].Units, 'none') then Spectra[idx].Units := '';
        if SameText(Spectra[idx].Fcn, 'none') then Spectra[idx].Fcn := '';
      end

      else if cmd = '/run/beamOn' then
        Events := StrToInt64Def(WordAt(w, 1), Events)

      else if (cmd = '/run/initialize') or (cmd = '/control/verbose')
           or (cmd = '/run/verbose') then
        // recognised, nothing to store

      else
      begin
        // Not a panel, so it is kept verbatim rather than thrown away
        if setupSeen then
          Commands[lineStage].Add(line)
        else
          Commands[stStart].Add(line);
        if AUnknown <> nil then AUnknown.Add(line);
        Continue;
      end;

      Inc(Result);
      // The set-up begins with the first command past the header lines
      if (cmd <> '/control/verbose') and (cmd <> '/run/verbose')
         and (cmd <> '/run/numberOfThreads') then
        setupSeen := True;
    end;
  finally
    w.Free;
    lines.Free;
  end;
end;

initialization
  CfgFmt := DefaultFormatSettings;
  CfgFmt.DecimalSeparator := '.';
  CfgFmt.ThousandSeparator := #0;

end.
