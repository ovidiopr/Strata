{==============================================================================
  StrataConfigCheck.pas: round-trips a configuration through both file formats.

  Writes a fully populated set-up as XML and as a Geant4 macro, reads each
  back, and compares the result field by field.  Needs neither a backend nor
  a display: TStrataConfig is plain data, which is the reason it lives
  outside the form.

      build/StrataConfigCheck [directory for the scratch files]
==============================================================================}

program StrataConfigCheck;

{$mode objfpc}{$H+}

uses
  Classes, SysUtils, Math, uStrataConfig, uStrataDatasets, uStrataFetch;

var
  Failures: Integer = 0;
  Checks: Integer = 0;

// The dataset probe tree, removed before it is built as well as after: a
// leftover file from an earlier run would make the directory look like an
// installed dataset and the test would pass for the wrong reason
procedure ScrubDatasetProbe(const ABase, ADir: string);
begin
  DeleteFile(ABase + PathDelim + ADir + PathDelim + 'data.txt');
  RemoveDir(ABase + PathDelim + ADir + PathDelim + 'sub');
  RemoveDir(ABase + PathDelim + ADir);
  RemoveDir(ABase);
end;

procedure Check(const AWhat: string; ACondition: Boolean; const AGot: string = '');
begin
  Inc(Checks);
  if ACondition then Exit;
  Inc(Failures);
  if AGot <> '' then
    WriteLn('FAILED  ', AWhat, '  (got ', AGot, ')')
  else
    WriteLn('FAILED  ', AWhat);
end;

procedure CheckStr(const AWhat, AExpected, AGot: string);
begin
  Check(AWhat + ' = ' + AExpected, AExpected = AGot, AGot);
end;

procedure CheckInt(const AWhat: string; AExpected, AGot: Int64);
begin
  Check(Format('%s = %d', [AWhat, AExpected]), AExpected = AGot,
    IntToStr(AGot));
end;

procedure CheckNum(const AWhat: string; AExpected, AGot: Double);
begin
  Check(Format('%s = %.6g', [AWhat, AExpected]), Abs(AExpected - AGot) < 1e-9,
    StrataNumToText(AGot));
end;

{ The set-up every round trip starts from. }
function MakeReference: TStrataConfig;
var
  c: TStrataConfig;
  i: Integer;
begin
  c := TStrataConfig.Create;
  c.Threads := 4;

  c.SizeYZ := 2.5;
  c.SizeUnit := 'cm';
  c.WorldMaterial := 'G4_Galactic';
  c.SetLayerCount(3);
  c.Layers[0].Thickness := 500; c.Layers[0].Units := 'nm';
  c.Layers[0].Material := 'SiliconNitride';
  c.Layers[1].Thickness := 20.5; c.Layers[1].Units := 'um';
  c.Layers[1].Material := 'Borosilicate';
  c.Layers[2].Thickness := 1;    c.Layers[2].Units := 'mm';
  c.Layers[2].Material := 'G4_Si';
  // One layer with its density overridden and one without, so both branches of
  // the optional density are exercised
  c.Layers[1].Density := 2.32; c.Layers[1].DensityUnit := 'g/cm3';
  // The last layer a tilted crystal with displaced atoms, the others amorphous
  c.Layers[2].Crystal := 'Si';
  c.Layers[2].Axis[0] := 1; c.Layers[2].Axis[1] := 1; c.Layers[2].Axis[2] := 0;
  c.Layers[2].Tilt := 5; c.Layers[2].Azimuth := 22.5;
  SetLength(c.Layers[2].Defects, 2);
  c.Layers[2].Defects[0].Depth := 0;   c.Layers[2].Defects[0].Fraction := 0.3;
  c.Layers[2].Defects[1].Depth := 250; c.Layers[2].Defects[1].Fraction := 0.05;

  i := c.AddMaterial;
  c.Materials[i].Name := 'Borosilicate';
  c.Materials[i].Density := 2.23;
  c.Materials[i].DensityUnit := 'g/cm3';
  c.Materials[i].ByAtoms := False;
  SetLength(c.Materials[i].Parts, 2);
  c.Materials[i].Parts[0].Kind := 'material';
  c.Materials[i].Parts[0].Name := 'G4_SILICON_DIOXIDE';
  c.Materials[i].Parts[0].Amount := 0.81;
  c.Materials[i].Parts[1].Kind := 'element';
  c.Materials[i].Parts[1].Name := 'B';
  c.Materials[i].Parts[1].Amount := 0.19;

  i := c.AddMaterial;
  c.Materials[i].Name := 'SiliconNitride';
  c.Materials[i].Density := 3.17;
  c.Materials[i].DensityUnit := 'g/cm3';
  c.Materials[i].ByAtoms := True;
  SetLength(c.Materials[i].Parts, 2);
  c.Materials[i].Parts[0].Kind := 'element';
  c.Materials[i].Parts[0].Name := 'Si';
  c.Materials[i].Parts[0].Amount := 3;
  c.Materials[i].Parts[1].Kind := 'element';
  c.Materials[i].Parts[1].Name := 'N';
  c.Materials[i].Parts[1].Amount := 4;

  // Isotopes go by mass fraction only
  i := c.AddMaterial;
  c.Materials[i].Name := 'EnrichedUranium';
  c.Materials[i].Density := 19.1;
  c.Materials[i].DensityUnit := 'g/cm3';
  c.Materials[i].ByAtoms := False;
  SetLength(c.Materials[i].Parts, 2);
  c.Materials[i].Parts[0].Kind := 'isotope';
  c.Materials[i].Parts[0].Name := 'U235';
  c.Materials[i].Parts[0].Amount := 0.05;
  c.Materials[i].Parts[1].Kind := 'isotope';
  c.Materials[i].Parts[1].Name := 'U238';
  c.Materials[i].Parts[1].Amount := 0.95;

  i := c.AddVoxel;
  c.Voxels[i].SizeX := 0.5;  c.Voxels[i].SizeY := 200;
  c.Voxels[i].SizeZ := 200;  c.Voxels[i].SizeUnit := 'um';
  c.Voxels[i].PosX := -9.75; c.Voxels[i].PosY := 0;
  c.Voxels[i].PosZ := 0;     c.Voxels[i].PosUnit := 'um';
  i := c.AddVoxel;
  c.Voxels[i].SizeX := 2;    c.Voxels[i].SizeY := 0.2;
  c.Voxels[i].SizeZ := 0.2;  c.Voxels[i].SizeUnit := 'mm';
  c.Voxels[i].PosX := 0.125; c.Voxels[i].PosY := -0.05;
  c.Voxels[i].PosZ := 0.05;  c.Voxels[i].PosUnit := 'mm';

  c.SavePrimaries := True;
  c.SaveCascades := True;
  c.PrimariesName := 'run42-primaries.txt';
  c.CascadesName := 'run42-cascades.txt';

  c.RandomEngine := 'mixmax';
  c.RandomRandomize := False;
  c.RandomSeed1 := 987654321;
  c.RandomSeed2 := 123456789;

  // A field in every component, with a unit that is not the default, so a
  // round trip that dropped the unit or a component would show
  c.FieldOn := True;
  c.FieldBx := 0.25;
  c.FieldBy := -1.5;
  c.FieldBz := 5;
  c.FieldUnit := 'T';
  c.FieldMinStep := 0.5;
  c.FieldMinStepUnit := 'um';
  c.FieldStepper := 4;

  c.Particle := 'ion';
  c.IonZ := 18; c.IonA := 40; c.IonQ := -1;
  c.Energy := 1.75;
  c.EnergyUnit := 'MeV';
  c.BeamRadius := 0.25;
  c.Events := 50000;

  c.PhysicsList := 'standardNR';
  c.OptionalPhysics.Add('elastic');
  c.OptionalPhysics.Add('stopping');

  i := c.AddSpectrum;
  c.Spectra[i].Id := 1; c.Spectra[i].Bins := 50;
  c.Spectra[i].Min := 0; c.Spectra[i].Max := 20.5; c.Spectra[i].Units := 'um';
  i := c.AddSpectrum;
  c.Spectra[i].Id := 2; c.Spectra[i].Bins := 100;
  c.Spectra[i].Min := 0; c.Spectra[i].Max := 20.5; c.Spectra[i].Units := 'um';

  c.OutputBase := 'case-ion';
  // Persisted in both the .scf and the macro but, until this line, compared
  // by nothing: the one field of the record the suite never looked at
  c.OutputFolder := 'results';
  c.BeamAngle := -7.5;
  c.Temperature := 77;
  Result := c;
end;

{ A length survives a round trip as a PHYSICAL quantity, not as a spelling:
  the macro writes every length in the problem's own unit, so a configuration
  mixing nm, um and cm comes back in one of them.  500 nm and 0.0005 mm are
  the same length and both are correct. }
procedure CheckLength(const AWhat: String; ARefValue: Double;
  const ARefUnit: String; AGotValue: Double; const AGotUnit: String);
var
  a, b: Double;
begin
  a := ARefValue * StrataUnitFactor(sqLength, ARefUnit);
  b := AGotValue * StrataUnitFactor(sqLength, AGotUnit);
  Check(Format('%s = %s %s', [AWhat, StrataNumToText(AGotValue), AGotUnit]),
    Abs(a - b) <= 1e-9 * Max(1, Abs(a)));
end;

{ Everything both formats are expected to carry. }
{ AAll compares the groups that are normally only looked at when their
  flag is set.  Reset needs that: a fresh configuration has every flag off,
  so the guards would skip exactly the fields a forgotten line in Clear
  leaves behind -- which is how a deliberately broken Clear first passed
  this suite. }
procedure Compare(const AVia: string; ARef, AGot: TStrataConfig;
                  AAll: Boolean = False);
var
  i, j, p, q: Integer;
  stage: TStrataStage;
begin
  for stage := Low(TStrataStage) to High(TStrataStage) do
    CheckStr(AVia + ': commands for ' + StrataStageName[stage],
      Trim(ARef.Commands[stage].Text), Trim(AGot.Commands[stage].Text));

  CheckInt(AVia + ': threads', ARef.Threads, AGot.Threads);
  CheckLength(AVia + ': transverse size', ARef.SizeYZ, ARef.SizeUnit,
    AGot.SizeYZ, AGot.SizeUnit);
  CheckStr(AVia + ': world material', ARef.WorldMaterial, AGot.WorldMaterial);

  CheckInt(AVia + ': layer count', Length(ARef.Layers), Length(AGot.Layers));
  if Length(ARef.Layers) = Length(AGot.Layers) then
    for i := 0 to High(ARef.Layers) do
    begin
      CheckLength(Format('%s: layer %d thickness', [AVia, i]),
        ARef.Layers[i].Thickness, ARef.Layers[i].Units,
        AGot.Layers[i].Thickness, AGot.Layers[i].Units);
      CheckStr(Format('%s: layer %d material', [AVia, i]),
        ARef.Layers[i].Material, AGot.Layers[i].Material);
      CheckNum(Format('%s: layer %d density', [AVia, i]),
        ARef.Layers[i].Density, AGot.Layers[i].Density);
      if ARef.Layers[i].Density > 0 then
        CheckStr(Format('%s: layer %d density unit', [AVia, i]),
          ARef.Layers[i].DensityUnit, AGot.Layers[i].DensityUnit);
      CheckStr(Format('%s: layer %d crystal', [AVia, i]),
        ARef.Layers[i].Crystal, AGot.Layers[i].Crystal);
      if ARef.Layers[i].Crystal <> '' then
      begin
        CheckInt(Format('%s: layer %d axis u', [AVia, i]), ARef.Layers[i].Axis[0], AGot.Layers[i].Axis[0]);
        CheckInt(Format('%s: layer %d axis v', [AVia, i]), ARef.Layers[i].Axis[1], AGot.Layers[i].Axis[1]);
        CheckInt(Format('%s: layer %d axis w', [AVia, i]), ARef.Layers[i].Axis[2], AGot.Layers[i].Axis[2]);
        CheckNum(Format('%s: layer %d tilt', [AVia, i]), ARef.Layers[i].Tilt, AGot.Layers[i].Tilt);
        CheckNum(Format('%s: layer %d azimuth', [AVia, i]), ARef.Layers[i].Azimuth, AGot.Layers[i].Azimuth);
        CheckInt(Format('%s: layer %d defect points', [AVia, i]),
          Length(ARef.Layers[i].Defects), Length(AGot.Layers[i].Defects));
        if Length(ARef.Layers[i].Defects) = Length(AGot.Layers[i].Defects) then
          for j := 0 to High(ARef.Layers[i].Defects) do
          begin
            CheckNum(Format('%s: layer %d defect %d depth', [AVia, i, j]),
              ARef.Layers[i].Defects[j].Depth, AGot.Layers[i].Defects[j].Depth);
            CheckNum(Format('%s: layer %d defect %d fraction', [AVia, i, j]),
              ARef.Layers[i].Defects[j].Fraction, AGot.Layers[i].Defects[j].Fraction);
          end;
      end;
    end;

  CheckInt(AVia + ': material count', Length(ARef.Materials),
    Length(AGot.Materials));
  if Length(ARef.Materials) = Length(AGot.Materials) then
    for i := 0 to High(ARef.Materials) do
    begin
      CheckStr(Format('%s: material %d name', [AVia, i]),
        ARef.Materials[i].Name, AGot.Materials[i].Name);
      CheckNum(Format('%s: material %d density', [AVia, i]),
        ARef.Materials[i].Density, AGot.Materials[i].Density);
      CheckStr(Format('%s: material %d density unit', [AVia, i]),
        ARef.Materials[i].DensityUnit, AGot.Materials[i].DensityUnit);
      Check(Format('%s: material %d composition mode', [AVia, i]),
        ARef.Materials[i].ByAtoms = AGot.Materials[i].ByAtoms);
      CheckInt(Format('%s: material %d constituents', [AVia, i]),
        Length(ARef.Materials[i].Parts), Length(AGot.Materials[i].Parts));
      if Length(ARef.Materials[i].Parts) = Length(AGot.Materials[i].Parts) then
        for p := 0 to High(ARef.Materials[i].Parts) do
        begin
          CheckStr(Format('%s: material %d part %d kind', [AVia, i, p]),
            ARef.Materials[i].Parts[p].Kind, AGot.Materials[i].Parts[p].Kind);
          CheckStr(Format('%s: material %d part %d name', [AVia, i, p]),
            ARef.Materials[i].Parts[p].Name, AGot.Materials[i].Parts[p].Name);
          CheckNum(Format('%s: material %d part %d amount', [AVia, i, p]),
            ARef.Materials[i].Parts[p].Amount,
            AGot.Materials[i].Parts[p].Amount);
        end;
    end;

  CheckInt(AVia + ': voxel count', Length(ARef.Voxels), Length(AGot.Voxels));
  if Length(ARef.Voxels) = Length(AGot.Voxels) then
    for i := 0 to High(ARef.Voxels) do
    begin
      CheckLength(Format('%s: voxel %d sizeX', [AVia, i]),
        ARef.Voxels[i].SizeX, ARef.Voxels[i].SizeUnit,
        AGot.Voxels[i].SizeX, AGot.Voxels[i].SizeUnit);
      CheckLength(Format('%s: voxel %d sizeY', [AVia, i]),
        ARef.Voxels[i].SizeY, ARef.Voxels[i].SizeUnit,
        AGot.Voxels[i].SizeY, AGot.Voxels[i].SizeUnit);
      CheckLength(Format('%s: voxel %d sizeZ', [AVia, i]),
        ARef.Voxels[i].SizeZ, ARef.Voxels[i].SizeUnit,
        AGot.Voxels[i].SizeZ, AGot.Voxels[i].SizeUnit);
      CheckLength(Format('%s: voxel %d posX', [AVia, i]),
        ARef.Voxels[i].PosX, ARef.Voxels[i].PosUnit,
        AGot.Voxels[i].PosX, AGot.Voxels[i].PosUnit);
      CheckLength(Format('%s: voxel %d posY', [AVia, i]),
        ARef.Voxels[i].PosY, ARef.Voxels[i].PosUnit,
        AGot.Voxels[i].PosY, AGot.Voxels[i].PosUnit);
      CheckLength(Format('%s: voxel %d posZ', [AVia, i]),
        ARef.Voxels[i].PosZ, ARef.Voxels[i].PosUnit,
        AGot.Voxels[i].PosZ, AGot.Voxels[i].PosUnit);
    end;

  Check(AVia + ': save primaries', ARef.SavePrimaries = AGot.SavePrimaries);
  Check(AVia + ': save cascades', ARef.SaveCascades = AGot.SaveCascades);
  CheckStr(AVia + ': primaries file', ARef.PrimariesName, AGot.PrimariesName);
  CheckStr(AVia + ': cascades file', ARef.CascadesName, AGot.CascadesName);

  CheckStr(AVia + ': random engine', ARef.RandomEngine, AGot.RandomEngine);
  Check(AVia + ': seeding mode',
    ARef.RandomRandomize = AGot.RandomRandomize);
  CheckInt(AVia + ': seed 1', ARef.RandomSeed1, AGot.RandomSeed1);
  { A field that is off is not written, so only its flag survives }
  Check(AVia + ': field on', ARef.FieldOn = AGot.FieldOn);
  if ARef.FieldOn or AAll then
  begin
    CheckNum(AVia + ': field Bx', ARef.FieldBx, AGot.FieldBx);
    CheckNum(AVia + ': field By', ARef.FieldBy, AGot.FieldBy);
    CheckNum(AVia + ': field Bz', ARef.FieldBz, AGot.FieldBz);
    CheckStr(AVia + ': field unit', ARef.FieldUnit, AGot.FieldUnit);
    CheckNum(AVia + ': field minimum step', ARef.FieldMinStep, AGot.FieldMinStep);
    CheckStr(AVia + ': field step unit', ARef.FieldMinStepUnit, AGot.FieldMinStepUnit);
    CheckInt(AVia + ': field stepper', ARef.FieldStepper, AGot.FieldStepper);
  end;
  CheckInt(AVia + ': seed 2', ARef.RandomSeed2, AGot.RandomSeed2);

  CheckStr(AVia + ': particle', ARef.Particle, AGot.Particle);
  CheckInt(AVia + ': ion Z', ARef.IonZ, AGot.IonZ);
  CheckInt(AVia + ': ion A', ARef.IonA, AGot.IonA);
  CheckInt(AVia + ': ion charge', ARef.IonQ, AGot.IonQ);
  CheckNum(AVia + ': energy', ARef.Energy, AGot.Energy);
  CheckStr(AVia + ': energy unit', ARef.EnergyUnit, AGot.EnergyUnit);
  CheckNum(AVia + ': beam radius', ARef.BeamRadius, AGot.BeamRadius);
  CheckInt(AVia + ': events', ARef.Events, AGot.Events);

  CheckStr(AVia + ': physics list', ARef.PhysicsList, AGot.PhysicsList);
  CheckStr(AVia + ': optional physics', ARef.OptionalPhysics.CommaText,
    AGot.OptionalPhysics.CommaText);

  CheckInt(AVia + ': spectrum count', Length(ARef.Spectra),
    Length(AGot.Spectra));
  if Length(ARef.Spectra) = Length(AGot.Spectra) then
    for i := 0 to High(ARef.Spectra) do
    begin
      CheckInt(Format('%s: spectrum %d id', [AVia, i]),
        ARef.Spectra[i].Id, AGot.Spectra[i].Id);
      CheckInt(Format('%s: spectrum %d bins', [AVia, i]),
        ARef.Spectra[i].Bins, AGot.Spectra[i].Bins);
      CheckNum(Format('%s: spectrum %d min', [AVia, i]),
        ARef.Spectra[i].Min, AGot.Spectra[i].Min);
      CheckNum(Format('%s: spectrum %d max', [AVia, i]),
        ARef.Spectra[i].Max, AGot.Spectra[i].Max);
      CheckStr(Format('%s: spectrum %d unit', [AVia, i]),
        ARef.Spectra[i].Units, AGot.Spectra[i].Units);
      CheckStr(Format('%s: spectrum %d binning function', [AVia, i]),
        ARef.Spectra[i].Fcn, AGot.Spectra[i].Fcn);
    end;

  Check(AVia + ': electric field flag', ARef.EFieldOn = AGot.EFieldOn);
  if ARef.EFieldOn or AAll then
  begin
    CheckNum(AVia + ': Ex', ARef.EFieldEx, AGot.EFieldEx);
    CheckNum(AVia + ': Ey', ARef.EFieldEy, AGot.EFieldEy);
    CheckNum(AVia + ': Ez', ARef.EFieldEz, AGot.EFieldEz);
    CheckStr(AVia + ': electric field unit', ARef.EFieldUnit, AGot.EFieldUnit);
    CheckNum(AVia + ': electric minimum step', ARef.EFieldMinStep, AGot.EFieldMinStep);
    CheckStr(AVia + ': electric step unit', ARef.EFieldMinStepUnit,
      AGot.EFieldMinStepUnit);
    CheckInt(AVia + ': electric stepper', ARef.EFieldStepper, AGot.EFieldStepper);
  end;

  Check(AVia + ': RBS flag', ARef.RBSOn = AGot.RBSOn);
  if ARef.RBSOn or AAll then
  begin
    CheckNum(AVia + ': RBS angle', ARef.RBSAngle, AGot.RBSAngle);
    CheckNum(AVia + ': RBS solid angle', ARef.RBSSolidAngle, AGot.RBSSolidAngle);
    CheckStr(AVia + ': RBS solid angle unit', ARef.RBSSolidAngleUnit,
      AGot.RBSSolidAngleUnit);
    CheckNum(AVia + ': RBS resolution', ARef.RBSResolution, AGot.RBSResolution);
    CheckStr(AVia + ': RBS resolution unit', ARef.RBSResolutionUnit,
      AGot.RBSResolutionUnit);
    Check(AVia + ': RBS tilt follows the beam', ARef.RBSTiltFollowsBeam = AGot.RBSTiltFollowsBeam);
    // A macro has no place for a tilt that is not in use
    if not ARef.RBSTiltFollowsBeam then
      CheckNum(AVia + ': RBS tilt', ARef.RBSTilt, AGot.RBSTilt);
    Check(AVia + ': RBS screening', ARef.RBSScreening = AGot.RBSScreening);
    CheckStr(AVia + ': RBS geometry', ARef.RBSGeometry, AGot.RBSGeometry);
    CheckNum(AVia + ': RBS resolution slope', ARef.RBSResolutionSlope, AGot.RBSResolutionSlope);
    Check(AVia + ': RBS straggling', ARef.RBSStraggling = AGot.RBSStraggling);
    Check(AVia + ': RBS isotopes', ARef.RBSIsotopes = AGot.RBSIsotopes);
    CheckStr(AVia + ': RBS dead layer', ARef.RBSDeadMaterial, AGot.RBSDeadMaterial);
    if ARef.RBSDeadMaterial <> '' then
    begin
      CheckNum(AVia + ': RBS dead layer thickness', ARef.RBSDeadThickness, AGot.RBSDeadThickness);
      CheckStr(AVia + ': RBS dead layer unit', ARef.RBSDeadThicknessUnit, AGot.RBSDeadThicknessUnit);
    end;
    Check(AVia + ': RBS cross-section tables', Length(ARef.RBSTables) = Length(AGot.RBSTables));
    for i := 0 to Min(High(ARef.RBSTables), High(AGot.RBSTables)) do
    begin
      CheckStr(AVia + ': RBS table file', ARef.RBSTables[i].FileName, AGot.RBSTables[i].FileName);
      CheckStr(AVia + ': RBS table target', ARef.RBSTables[i].Target, AGot.RBSTables[i].Target);
    end;
  end;
  // The comparison is the front end's own and is not in a macro
  if (Pos('xml', AVia) = 1) and (ARef.RBSOn or AAll) then
  begin
    CheckStr(AVia + ': RBS measured file', ARef.RBSMeasuredFile, AGot.RBSMeasuredFile);
    Check(AVia + ': RBS measured column', ARef.RBSMeasuredColumn = AGot.RBSMeasuredColumn);
    CheckNum(AVia + ': RBS calibration offset', ARef.RBSCalOffset, AGot.RBSCalOffset);
    CheckNum(AVia + ': RBS calibration gain', ARef.RBSCalGain, AGot.RBSCalGain);
    CheckNum(AVia + ': RBS charge', ARef.RBSCharge, AGot.RBSCharge);
    Check(AVia + ': RBS charge state', ARef.RBSChargeState = AGot.RBSChargeState);
    Check(AVia + ': RBS fit window', (ARef.RBSFitFrom = AGot.RBSFitFrom) and (ARef.RBSFitTo = AGot.RBSFitTo));
  end;

  Check(AVia + ': damage flag', ARef.DamageOn = AGot.DamageOn);
  Check(AVia + ': damage materials', Length(ARef.Damage) = Length(AGot.Damage));
  if Length(ARef.Damage) = Length(AGot.Damage) then
    for i := 0 to High(ARef.Damage) do
    begin
      CheckStr(AVia + ': damage material', ARef.Damage[i].Material, AGot.Damage[i].Material);
      CheckNum(AVia + ': damage Ed', ARef.Damage[i].Ed, AGot.Damage[i].Ed);
      CheckStr(AVia + ': damage Ed unit', StrataEdUnit(ARef.Damage[i].EdUnit), StrataEdUnit(AGot.Damage[i].EdUnit));
      Check(AVia + ': damage has arc', ARef.Damage[i].HasArc = AGot.Damage[i].HasArc);
      if ARef.Damage[i].HasArc or AAll then
      begin
        CheckNum(AVia + ': damage b', ARef.Damage[i].ArcB, AGot.Damage[i].ArcB);
        CheckNum(AVia + ': damage c', ARef.Damage[i].ArcC, AGot.Damage[i].ArcC);
      end;
    end;

  Check(AVia + ': fluorescence', ARef.EmFluo = AGot.EmFluo);
  Check(AVia + ': Auger', ARef.EmAuger = AGot.EmAuger);
  Check(AVia + ': Auger cascade', ARef.EmAugerCascade = AGot.EmAugerCascade);
  Check(AVia + ': PIXE', ARef.EmPixe = AGot.EmPixe);
  Check(AVia + ': de-excitation ignores the cut',
    ARef.EmDeexIgnoreCut = AGot.EmDeexIgnoreCut);

  Check(AVia + ': cut flag', ARef.CutOn = AGot.CutOn);
  if ARef.CutOn or AAll then
  begin
    CheckNum(AVia + ': cut', ARef.Cut, AGot.Cut);
    CheckStr(AVia + ': cut unit', ARef.CutUnit, AGot.CutUnit);
  end;
  for q := 0 to High(ARef.ParticleCut) do
  begin
    CheckStr(AVia + ': ' + kCutParticles[q] + ' cut unit',
      ARef.ParticleCutUnit[q], AGot.ParticleCutUnit[q]);
    if (ARef.ParticleCutUnit[q] <> '') or AAll then
      CheckNum(AVia + ': ' + kCutParticles[q] + ' cut',
        ARef.ParticleCut[q], AGot.ParticleCut[q]);
  end;

  Check(AVia + ': step limit flag', ARef.StepMaxOn = AGot.StepMaxOn);
  if ARef.StepMaxOn or AAll then
  begin
    CheckNum(AVia + ': step limit', ARef.StepMax, AGot.StepMax);
    CheckStr(AVia + ': step limit unit', ARef.StepMaxUnit, AGot.StepMaxUnit);
  end;
  CheckInt(AVia + ': killSecondaries', ARef.KillSecondaries, AGot.KillSecondaries);
  if True then
  begin
  end;

  CheckStr(AVia + ': output file name', ARef.OutputBase, AGot.OutputBase);
  CheckStr(AVia + ': output folder', ARef.OutputFolder, AGot.OutputFolder);
  CheckNum(AVia + ': beam angle', ARef.BeamAngle, AGot.BeamAngle);
  CheckNum(AVia + ': target temperature', ARef.Temperature, AGot.Temperature);
end;

var
  dir, xmlFile, macFile: string;
  ref, back, first, fresh: TStrataConfig;
  unknown, macro: TStringList;
  recognised: Integer;
  i, nRequired, j, nMacros, kept: Integer;
  hex: Boolean;
  probe, macroDir: String;
  stage: TStrataStage;
  sr: TSearchRec;
  defectFile, defectError: String;
  defectOk: Boolean;
  defectPoints: TStrataDefectPoints;
begin
  dir := ParamStr(1);
  if dir = '' then dir := GetTempDir;
  dir := IncludeTrailingPathDelimiter(dir);
  xmlFile := dir + 'strata-config-check.xml';
  macFile := dir + 'strata-config-check.mac';

  ref := MakeReference;
  unknown := TStringList.Create;
  macro := TStringList.Create;
  try
    { --- XML --------------------------------------------------------- }
    ref.SaveToXML(xmlFile);
    Check('the XML file was written', FileExists(xmlFile));
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml', ref, back);
    finally
      back.Free;
    end;

    { --- macro ------------------------------------------------------- }
    ref.SaveToMacro(macFile);
    Check('the macro was written', FileExists(macFile));
    macro.LoadFromFile(macFile);
    Check('the macro initialises before the beam is set',
      macro.IndexOf('/run/initialize') > 0);

    back := TStrataConfig.Create;
    try
      recognised := back.LoadFromMacro(macFile, unknown);
      Check(Format('every command in the macro was understood (%d read, '
        + '%d not)', [recognised, unknown.Count]), unknown.Count = 0);
      if unknown.Count > 0 then
        WriteLn('        first unrecognised: ', unknown[0]);
      Compare('macro', ref, back);
    finally
      back.Free;
    end;

    { --- the macro has to be reproducible ---------------------------- }
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      back.SaveToMacro(macFile + '.2');
      macro.LoadFromFile(macFile);
      unknown.LoadFromFile(macFile + '.2');
      { the header carries a timestamp, so compare everything below it }
      while (macro.Count > 0) and (Pos('/', macro[0]) <> 1) do macro.Delete(0);
      while (unknown.Count > 0) and (Pos('/', unknown[0]) <> 1) do unknown.Delete(0);
      Check('writing the macro again gives the same commands',
        macro.Text = unknown.Text);
      DeleteFile(macFile + '.2');
    finally
      back.Free;
    end;

    { --- the start box, which runs before the materials --------------- }
    ref.Commands[stStart].Text := '/tracking/verbose 0';
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml start box', ref, back);
    finally
      back.Free;
    end;
    // A file written before the start box calls it 'geometry'
    macro.LoadFromFile(xmlFile);
    macro.Text := StringReplace(macro.Text, 'stage="start"', 'stage="geometry"', []);
    macro.SaveToFile(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      CheckStr('the old geometry box is read as the start box',
        '/tracking/verbose 0', Trim(back.Commands[stStart].Text));
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    j := -1;
    for i := macro.Count - 1 downto 0 do
      if Pos('/strata/material/create', macro[i]) = 1 then j := i;
    Check('the start box comes before the first material',
      (macro.IndexOf('/tracking/verbose 0') >= 0)
      and (macro.IndexOf('/tracking/verbose 0') < j));
    Check('the isotopes are written by mass fraction',
      macro.IndexOf('/strata/material/addIsotope U 235 0.05') > 0);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      Compare('macro start box', ref, back);
    finally
      back.Free;
    end;
    ref.Commands[stStart].Clear;

    { --- an element stored as G4_Si by an earlier picker is read as Si ---- }
    macro.Text := '<?xml version="1.0"?>' + LineEnding
      + '<strata-configuration version="1"><materials>' + LineEnding
      + '<material name="OldPick" density="2.33" densityUnit="g/cm3" composition="massFractions">' + LineEnding
      + '<constituent kind="element" name="G4_Si" amount="0.5"/>' + LineEnding
      + '<constituent kind="material" name="G4_Si" amount="0.5"/>' + LineEnding
      + '</material></materials></strata-configuration>';
    macro.SaveToFile(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Check('the old element file has its material', Length(back.Materials) = 1);
      if Length(back.Materials) = 1 then
      begin
        CheckStr('an element G4_Si is read as Si', 'Si', back.Materials[0].Parts[0].Name);
        CheckStr('a material G4_Si is left alone', 'G4_Si', back.Materials[0].Parts[1].Name);
      end;
    finally
      back.Free;
    end;

    { --- the electric field, which excludes the magnetic one ----------

      Both setups install themselves on the one global field manager, so a
      configuration may carry one or the other.  The reference carries a
      magnetic field, so the electric one is round-tripped on its own. }
    ref.FieldOn := False;
    ref.EFieldOn := True;
    ref.EFieldEx := 12.5;
    ref.EFieldEy := -3;
    ref.EFieldEz := 400;
    ref.EFieldUnit := 'kV/m';
    ref.EFieldMinStep := 2.5;
    ref.EFieldMinStepUnit := 'um';
    ref.EFieldStepper := 5;
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml efield', ref, back);
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    Check('the macro sets the electric field',
      macro.IndexOf('/strata/EField/update') > 0);
    Check('and not the magnetic one as well',
      macro.IndexOf('/strata/BField/update') < 0);
    back := TStrataConfig.Create;
    try
      recognised := back.LoadFromMacro(macFile, unknown);
      Compare('macro efield', ref, back);
    finally
      back.Free;
    end;
    ref.EFieldOn := False;
    ref.FieldOn := True;

    { --- Auger and its cascade are one switch in Geant4: the last command wins --- }
    macro.Clear;
    macro.Add('/process/em/auger true');
    macro.Add('/process/em/augerCascade false');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      Check('Auger switched off by its cascade is off', not (back.EmAuger or back.EmAugerCascade));
    finally
      back.Free;
    end;

    { --- a command can go on in the next line --- }
    macro.Clear;
    macro.Add('/strata/geometry/layerNumber \');
    macro.Add('  2   # two of them');
    macro.Add('/strata/geometry/layerThickness _');
    macro.Add('1 \   # the second');
    macro.Add('300 nm');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      Check('a continued command is read whole', Length(back.Layers) = 2);
      if Length(back.Layers) = 2 then
        CheckNum('and one over three lines', 300, back.Layers[1].Thickness);
    finally
      back.Free;
    end;

    { --- the engine has one field, the last one given --- }
    macro.Clear;
    macro.Add('/strata/BField/setValue 0 0 1 tesla');
    macro.Add('/strata/EField/setValue 5 0 0 megavolt/m');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      Check('an electric field after a magnetic one replaces it', back.EFieldOn and not back.FieldOn);
      macro.Add('/strata/BField/setValue 0 0 0 tesla');
      macro.Add('/strata/BField/update');
      macro.SaveToFile(macFile);
      back.LoadFromMacro(macFile, nil);
      Check('no magnetic field leaves the electric one', back.EFieldOn and not back.FieldOn);
      macro.Add('/strata/BField/setValue 0 0 2 tesla');
      macro.SaveToFile(macFile);
      back.LoadFromMacro(macFile, nil);
      Check('a magnetic one after it replaces it', back.FieldOn and not back.EFieldOn);
    finally
      back.Free;
    end;

    { --- a macro without a list runs with the engine's own --- }
    macro.Clear;
    macro.Add('/run/initialize');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, nil);
      Check('a macro without a physics list gets the engine''s',
        back.PhysicsList = 'standard_opt0', back.PhysicsList);
      macro.Insert(0, '/strata/physics/addPhysics elastic');
      macro.SaveToFile(macFile);
      back.LoadFromMacro(macFile, nil);
      Check('and so does one that only adds a component',
        (back.PhysicsList = 'standard_opt0') and (back.OptionalPhysics.IndexOf('elastic') = 0),
        back.PhysicsList);
    finally
      back.Free;
    end;

    { --- the backscattering detector --- }
    ref.RBSOn := True;
    ref.RBSAngle := 170;
    ref.RBSSolidAngle := 2.4;
    ref.RBSSolidAngleUnit := 'msr';
    ref.RBSResolution := 18;
    ref.RBSResolutionUnit := 'keV';
    ref.RBSTilt := 7;
    ref.RBSTiltFollowsBeam := False;
    ref.RBSScreening := False;
    ref.RBSGeometry := 'Cornell';
    ref.RBSResolutionSlope := 0.004;
    ref.RBSStraggling := False;
    ref.RBSIsotopes := False;
    ref.RBSDeadMaterial := 'G4_Si';
    ref.RBSDeadThickness := 50;
    ref.RBSDeadThicknessUnit := 'nm';
    SetLength(ref.RBSTables, 2);
    ref.RBSTables[0].FileName := 'my tables/o16.r33';
    ref.RBSTables[0].Target := 'O';
    ref.RBSTables[1].FileName := 'c12.r33';
    ref.RBSTables[1].Target := '';
    ref.RBSMeasuredFile := 'data/run 7.dat';
    ref.RBSMeasuredColumn := 3;
    ref.RBSCalOffset := 76.5;
    ref.RBSCalGain := 2.255;
    ref.RBSCharge := 12.5;
    ref.RBSChargeState := 2;
    ref.RBSFitFrom := 300;
    ref.RBSFitTo := 950;
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml rbs', ref, back);
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    Check('the macro turns the detector on',
      macro.IndexOf('/strata/rbs/enable true') > 0);
    Check('and says so when screening is off',
      macro.IndexOf('/strata/rbs/screening false') > 0);
    Check('a table path with a blank is quoted',
      macro.IndexOf('/strata/rbs/crossSection/load "my tables/o16.r33" O') > 0);
    back := TStrataConfig.Create;
    try
      recognised := back.LoadFromMacro(macFile, unknown);
      Compare('macro rbs', ref, back);
    finally
      back.Free;
    end;

    { A tilt of zero that was set is not the same as one that follows the beam }
    ref.RBSTilt := 0;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    Check('a tilt of zero is written when it was set', macro.IndexOf('/strata/rbs/tilt 0 deg') > 0);
    ref.RBSTiltFollowsBeam := True;
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.RBSTiltFollowsBeam := False;
      back.LoadFromXML(xmlFile);
      Compare('xml rbs tilt from the beam', ref, back);
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    Check('and not when it follows the beam', Pos('/strata/rbs/tilt', macro.Text) = 0);
    macro.LoadFromFile(xmlFile);
    macro.Text := StringReplace(macro.Text, 'tiltFollowsBeam="yes"', '', [rfReplaceAll]);
    macro.Text := StringReplace(macro.Text, 'tilt="0"', 'tilt="7"', [rfReplaceAll]);
    macro.SaveToFile(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Check('an older file with a tilt keeps it', (not back.RBSTiltFollowsBeam) and (back.RBSTilt = 7));
    finally
      back.Free;
    end;
    ref.RBSTilt := 7;
    ref.RBSTiltFollowsBeam := False;
    ref.RBSOn := False;
    SetLength(ref.RBSTables, 0);
    ref.RBSMeasuredFile := '';

    { --- displacement damage: one material with arc constants, one without,
      the second given in keV to check the conversion on the way in --- }
    ref.DamageOn := True;
    i := ref.DamageFor('Alloy');
    ref.Damage[i].Ed := 44.3;
    ref.Damage[i].HasArc := True;
    ref.Damage[i].ArcB := -0.56;
    ref.Damage[i].ArcC := 0.12;
    i := ref.DamageFor('G4_Si');
    ref.Damage[i].Ed := 15;
    // Shown and written in keV, still kept in eV
    ref.Damage[i].EdUnit := 'keV';
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml damage', ref, back);
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    back := TStrataConfig.Create;
    try
      recognised := back.LoadFromMacro(macFile, unknown);
      Compare('macro damage', ref, back);
    finally
      back.Free;
    end;
    macro.Clear;
    macro.Add('/strata/damage/setEd G4_Si 0.015 keV');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, unknown);
      Check('Ed given in keV is kept in eV',
            (Length(back.Damage) = 1) and (Abs(back.Damage[0].Ed - 15) < 1e-9));
      Check('Ed keeps the unit it was given in',
            (Length(back.Damage) = 1) and (back.Damage[0].EdUnit = 'keV'));
    finally
      back.Free;
    end;
    { File names with blanks: Geant4 takes the rest of the line }
    macro.Clear;
    macro.Add('/strata/files/setPrimariesName prim list.txt');
    macro.Add('/strata/files/setCascadesName casc#2.txt   # a comment');
    macro.Add('/run/initialize');
    macro.Add('/analysis/setFileName ' + PathDelim + 'My Runs' + PathDelim + 'run 1');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, unknown);
      CheckStr('a track file name with a blank', 'prim list.txt', back.PrimariesName);
      CheckStr('a # inside a name is not a comment', 'casc#2.txt', back.CascadesName);
      CheckStr('an output folder with a blank', PathDelim + 'My Runs', back.OutputFolder);
      CheckStr('and the file name', 'run 1', back.OutputBase);
    finally
      back.Free;
    end;

    { A cut for one particle is kept when it is the only tracking option }
    back := TStrataConfig.Create;
    try
      back.ParticleCut[1] := 5;
      back.ParticleCutUnit[1] := 'nm';
      back.SaveToXML(xmlFile);
      back.LoadFromXML(xmlFile);
      Check('the cut of one particle alone is saved',
        (not back.CutOn) and (back.ParticleCutUnit[1] = 'nm') and (back.ParticleCut[1] = 5));
    finally
      back.Free;
    end;

    { The de-excitation switches only act before the physics tables are built }
    back := TStrataConfig.Create;
    try
      back.EmPixe := True;
      back.EmFluo := True;
      back.SaveToMacro(macFile);
      macro.LoadFromFile(macFile);
      Check('PIXE is switched on before /run/initialize',
        (macro.IndexOf('/process/em/pixe true') > 0)
        and (macro.IndexOf('/process/em/pixe true') < macro.IndexOf('/run/initialize')));
    finally
      back.Free;
    end;

    { Units: the ones the configuration does not keep are converted, and one
      left out is the one Geant4 takes }
    macro.Clear;
    macro.Add('/strata/geometry/setSizeYZ 2 centimeter');
    macro.Add('/strata/geometry/layerThickness 0 50 angstrom');
    macro.Add('/strata/geometry/layerMaterial 0 G4_Si 2329 kg/m3');
    macro.Add('/run/setCut 0.5');
    macro.Add('/run/initialize');
    macro.Add('/strata/gun/rndBeam 3 nm');
    macro.Add('/strata/gun/angle 0.5 rad');
    macro.Add('/gun/energy 0.002');
    macro.Add('/strata/rbs/angle 2.9 rad');
    macro.Add('/strata/rbs/tilt 100 mrad');
    macro.Add('/strata/BField/setValue 0 0 5000 gauss');
    macro.Add('/strata/EField/setValue 5 0 0 megavolt/m');
    macro.SaveToFile(macFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile, unknown);
      CheckNum('beam size in nm', 3e-6, back.BeamRadius);
      CheckNum('beam angle in rad', 90/Pi, back.BeamAngle);
      CheckNum('detector angle in rad', 522/Pi, back.RBSAngle);
      CheckNum('sample tilt in mrad', 18/Pi, back.RBSTilt);
      CheckNum('thickness in angstrom', 5, back.Layers[0].Thickness);
      CheckStr('and its unit', 'nm', back.Layers[0].Units);
      CheckNum('density in kg/m3', 2.329, back.Layers[0].Density);
      CheckStr('a long unit name', 'cm', back.SizeUnit);
      CheckStr('a cut without a unit is in mm', 'mm', back.CutUnit);
      CheckStr('an energy without a unit is in GeV', 'GeV', back.EnergyUnit);
      CheckNum('magnetic field in gauss', 0.5, back.FieldBz);
      CheckNum('electric field in megavolt/m', 5, back.EFieldEx);
      CheckStr('and its unit as the window has it', 'MV/m', back.EFieldUnit);

      { The same for a configuration file written before }
      back.EFieldEx := 5;
      back.EFieldUnit := 'megavolt/m';
      back.FieldOn := False;
      back.Energy := 2;
      back.EnergyUnit := 'TeV';
      back.SaveToXML(xmlFile);
      back.LoadFromXML(xmlFile);
      CheckStr('a field unit in a configuration file', 'MV/m', back.EFieldUnit);
      CheckNum('keeps the field', 5, back.EFieldEx);
      CheckNum('and TeV become GeV', 2000, back.Energy);
    finally
      back.Free;
    end;
    { A disabled table is still a table: it survives without the flag }
    ref.DamageOn := False;
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml damage off', ref, back);
    finally
      back.Free;
    end;
    { Left set, so that the reset below has a table to clear }
    ref.DamageOn := True;

    { --- de-excitation, cuts and the tracking limits ---

      These are the commands pixe.mac carried and the panels had nowhere to
      put, so they were kept as free text.  Now they have fields, and the
      point of this block is that the fields survive both files. }
    ref.EmFluo := True;
    ref.EmAuger := True;
    ref.EmAugerCascade := True;
    ref.EmPixe := True;
    ref.EmDeexIgnoreCut := True;
    ref.CutOn := True;
    ref.Cut := 1.5;
    ref.CutUnit := 'um';
    ref.ParticleCut[0] := 2.25;      // gamma, the one the macros override
    ref.ParticleCutUnit[0] := 'mm';
    ref.ParticleCut[2] := 13;        // e+, to prove the name survives XML
    ref.ParticleCutUnit[2] := 'um';
    ref.StepMaxOn := True;
    ref.StepMax := 10;
    ref.StepMaxUnit := 'nm';
    ref.KillSecondaries := 2;
    ref.SaveToXML(xmlFile);
    back := TStrataConfig.Create;
    try
      back.LoadFromXML(xmlFile);
      Compare('xml options', ref, back);
    finally
      back.Free;
    end;
    ref.SaveToMacro(macFile);
    macro.LoadFromFile(macFile);
    Check('the macro asks for PIXE',
      macro.IndexOf('/process/em/pixe true') > 0);
    Check('and sets the gamma cut by name',
      macro.IndexOf('/run/setCutForAGivenParticle gamma 2.25 mm') > 0);
    Check('and kills secondaries with its number',
      macro.IndexOf('/strata/stack/killSecondaries 2') > 0);
    Check('and puts the step limit after /run/initialize',
      macro.IndexOf('/strata/stepMax 10 nm') > macro.IndexOf('/run/initialize'));
    macro.Add('/strata/stepMax 0 nm');
    macro.SaveToFile(macFile + '.off');
    back := TStrataConfig.Create;
    try
      back.LoadFromMacro(macFile + '.off', unknown);
      Check('a step limit of zero is no limit', not back.StepMaxOn);
      DeleteFile(macFile + '.off');
    finally
      back.Free;
    end;
    back := TStrataConfig.Create;
    try
      recognised := back.LoadFromMacro(macFile, unknown);
      Compare('macro options', ref, back);
    finally
      back.Free;
    end;
    { --- Clear has to leave nothing behind ---

      ref is carrying every field the round trips above set, so clearing it
      and comparing against a configuration that was never touched is an
      exhaustive check on reset: a field Clear forgets shows up as a
      difference.  The written form is compared as well, because it covers
      the whole record without anyone having to keep a list of fields, and
      the list is exactly the thing that goes stale when a field is added. }
    ref.Clear;
    fresh := TStrataConfig.Create;
    try
      Compare('reset', fresh, ref, True);
      CheckStr('reset leaves the written form of a new configuration',
               fresh.ToText, ref.ToText);
    finally
      fresh.Free;
    end;

    { --- every macro in the tree survives being imported and written ---

      This is the check that would have caught the complaint it was written
      for: pixe.mac lost /run/setCut and the three /process/em switches on
      import, so the spectra it exists to produce came out empty.  Nothing
      the panels do not cover may be dropped, and writing the file again has
      to give a configuration that reads back the same. }
    { Run from the repository root, or from pascal/tests, or from a build
      directory beside either: look up from both places rather than
      assuming one }
    macroDir := '';
    for j := 0 to 1 do
    begin
      if j = 0 then probe := IncludeTrailingPathDelimiter(GetCurrentDir)
      else probe := ExtractFilePath(ExpandFileName(ParamStr(0)));
      for i := 0 to 4 do
      begin
        if DirectoryExists(probe + 'macros') then
        begin
          macroDir := IncludeTrailingPathDelimiter(probe + 'macros');
          Break;
        end;
        probe := probe + '..' + PathDelim;
      end;
      if macroDir <> '' then Break;
    end;
    if macroDir = '' then
      WriteLn('  NOTE: no macros directory beside the test, skipping the sweep')
    else
    begin
      nMacros := 0;
      if FindFirst(macroDir + '*.mac', faAnyFile, sr) = 0 then
      begin
        repeat
          Inc(nMacros);
          first := TStrataConfig.Create;
          back := TStrataConfig.Create;
          try
            unknown.Clear;
            first.LoadFromMacro(macroDir + sr.Name, unknown);
            kept := 0;
            for stage := Low(TStrataStage) to High(TStrataStage) do
              Inc(kept, first.Commands[stage].Count);
            Check(sr.Name + ': every line a panel does not cover is kept',
                  kept = unknown.Count,
                  Format('%d of %d', [kept, unknown.Count]));
            first.SaveToMacro(macFile + '.rt');
            back.LoadFromMacro(macFile + '.rt', nil);
            { A macro that fires several beams collapses to its last one, and
              the ion triple of an earlier beam is then inert: /gun/ion is
              only written when the particle is an ion, and Geant4 refuses it
              otherwise.  Compare what the configuration actually uses. }
            if not SameText(first.Particle, 'ion') then
            begin
              first.IonZ := 0; first.IonA := 0; first.IonQ := 0;
              back.IonZ := 0; back.IonA := 0; back.IonQ := 0;
            end;
            Check(sr.Name + ': reads back the same after being written',
                  first.ToText = back.ToText);
            DeleteFile(macFile + '.rt');
          finally
            first.Free;
            back.Free;
          end;
        until FindNext(sr) <> 0;
        FindClose(sr);
      end;
      Check('the macros directory was found', nMacros > 0, IntToStr(nMacros));
      WriteLn(Format('  %d macros imported and written back', [nMacros]));
    end;

    { --- the spellings that differ between the two vocabularies ------ }
    CheckStr('micro sign becomes u', 'um', StrataG4UnitSpelling('µm'));
    CheckStr('angstrom becomes Ang', 'Ang', StrataG4UnitSpelling('Å'));
    CheckStr('the caret goes', 'g/cm3', StrataG4UnitSpelling('g/cm^3'));
    CheckStr('an ASCII unit is left alone', 'MeV', StrataG4UnitSpelling('MeV'));
    CheckStr('surrounding space is trimmed', 'cm', StrataG4UnitSpelling('  cm '));

    { --- the units offered, and the problem's own unit among them ----- }
    CheckStr('the lengths offered', 'nm um mm cm m km',
      StrataUnitsOffered(sqLength));
    CheckStr('the energies offered', 'eV keV MeV GeV',
      StrataUnitsOffered(sqEnergy));
    CheckStr('one density unit is enough', 'g/cm3',
      StrataUnitsOffered(sqDensity));
    CheckStr('and one for a flux density', 'T', StrataUnitsOffered(sqField));
    CheckNum('cm is ten mm', 10, StrataUnitFactor(sqLength, 'cm'));
    CheckNum('the caret spelling is accepted too', 1,
      StrataUnitFactor(sqDensity, 'g/cm^3'));
    CheckNum('a unit not offered gives zero', 0,
      StrataUnitFactor(sqLength, 'Ang'));
    CheckNum('and so does one from another quantity', 0,
      StrataUnitFactor(sqEnergy, 'cm'));

    { A problem is written in one unit, and it is read off the problem.  The
      values here are in millimetres, the reference unit for a length. }
    CheckStr('a 5/20/100 nm multilayer is a problem in nm', 'nm',
      StrataProblemUnit(sqLength, [5e-6, 2e-5, 1e-4]));
    CheckStr('a 0.5/2/10 um stack is a problem in um', 'um',
      StrataProblemUnit(sqLength, [5e-4, 2e-3, 1e-2]));
    CheckStr('a 2/5 cm beam stop is a problem in cm', 'cm',
      StrataProblemUnit(sqLength, [20, 50]));
    CheckStr('a 2/3 m block is a problem in m', 'm',
      StrataProblemUnit(sqLength, [2e3, 3e3]));
    CheckStr('zeroes carry no scale and are ignored', 'nm',
      StrataProblemUnit(sqLength, [0, 5e-6, 0]));
    CheckStr('an all-zero set falls back to the reference unit', 'mm',
      StrataProblemUnit(sqLength, [0, 0]));
    CheckStr('and so does an empty one', 'mm', StrataProblemUnit(sqLength, []));
    CheckStr('a 10 keV beam is a problem in keV', 'keV',
      StrataProblemUnit(sqEnergy, [1e-2]));
    CheckStr('a 3 MeV beam is a problem in MeV', 'MeV',
      StrataProblemUnit(sqEnergy, [3]));
    { Nothing has to come out at 1e25 or 1e-25, which is the whole point }
    CheckStr('a density needs no choosing', 'g/cm3',
      StrataProblemUnit(sqDensity, [2.32]));
    CheckStr('nor does a field', 'T', StrataProblemUnit(sqField, [5e-5]));

    { --- the Geant4 dataset table and what reads it ------------------- }
    Check('twelve datasets are listed', kStrataDatasetCount = 12,
          IntToStr(kStrataDatasetCount));
    nRequired := 0;
    for i := 0 to kStrataDatasetCount - 1 do
    begin
      if kStrataDatasets[i].Required then Inc(nRequired);
      Check('dataset ' + IntToStr(i) + ' has a directory',
            kStrataDatasets[i].Directory <> '');
      Check('dataset ' + kStrataDatasets[i].Directory + ' has a variable',
            Copy(kStrataDatasets[i].Variable, 1, 2) = 'G4');
      Check('dataset ' + kStrataDatasets[i].Directory + ' has a .tar.gz',
            Copy(kStrataDatasets[i].Archive, Length(kStrataDatasets[i].Archive) - 6, 7)
            = '.tar.gz', kStrataDatasets[i].Archive);
      Check('dataset ' + kStrataDatasets[i].Directory + ' has a 32-digit checksum',
            Length(kStrataDatasets[i].MD5) = 32, kStrataDatasets[i].MD5);
      hex := True;
      for j := 1 to Length(kStrataDatasets[i].MD5) do
        if not (kStrataDatasets[i].MD5[j] in ['0'..'9', 'a'..'f', 'A'..'F']) then
          hex := False;
      Check('and it is hexadecimal', hex, kStrataDatasets[i].MD5);
    end;
    { The same seven the backend's own table marks, and the installers select }
    Check('seven of them are required', nRequired = 7, IntToStr(nRequired));

    { A directory holding nothing but subdirectories is the shared parent of
      all twelve, not a dataset.  Reporting that as installed would tell the
      user everything is there and then let Geant4 abort, which is the same
      trap the backend's HoldsDataset() avoids. }
    probe := IncludeTrailingPathDelimiter(GetTempDir) + 'strata-dataset-check';
    ScrubDatasetProbe(probe, kStrataDatasets[0].Directory);
    ForceDirectories(probe + PathDelim + kStrataDatasets[0].Directory);
    Check('a dataset directory that is not there is not present',
          not StrataDatasetPresent(probe + 'nowhere', kStrataDatasets[0]));
    Check('a directory holding only subdirectories is not a dataset',
          not StrataDatasetPresent(probe, kStrataDatasets[0]));
    ForceDirectories(probe + PathDelim + kStrataDatasets[0].Directory
                     + PathDelim + 'sub');
    Check('nor is one holding only a subdirectory of its own',
          not StrataDatasetPresent(probe, kStrataDatasets[0]));
    with TStringList.Create do
      try
        Add('x');
        SaveToFile(probe + PathDelim + kStrataDatasets[0].Directory
                   + PathDelim + 'data.txt');
      finally
        Free;
      end;
    Check('one holding a file of its own is',
          StrataDatasetPresent(probe, kStrataDatasets[0]));
    Check('an empty base directory is not', not StrataDatasetPresent('', kStrataDatasets[0]));

    ScrubDatasetProbe(probe, kStrataDatasets[0].Directory);

    // Profiles of displaced atoms read from a file
    defectFile := GetTempDir + 'strata-defects-check.txt';
    with TStringList.Create do
      try
        Add('# depth (nm) and fraction');
        Add('0   0.30');
        Add('');
        Add('250'#9'0.05   # tab-separated');
        Add('500, 0');
        SaveToFile(defectFile);
      finally
        Free;
      end;
    defectOk := StrataReadDefectFile(defectFile, defectPoints, defectError);
    Check('a profile of displaced atoms is read', defectOk, defectError);
    CheckInt('with every point', 3, Length(defectPoints));
    if Length(defectPoints) = 3 then
    begin
      CheckNum('the second depth', 250, defectPoints[1].Depth);
      CheckNum('the second fraction', 0.05, defectPoints[1].Fraction);
      CheckNum('the last depth', 500, defectPoints[2].Depth);
    end;
    with TStringList.Create do
      try
        Add('0 1.5');
        SaveToFile(defectFile);
      finally
        Free;
      end;
    defectOk := StrataReadDefectFile(defectFile, defectPoints, defectError);
    Check('a fraction above 1 is refused', not defectOk);
    with TStringList.Create do
      try
        Add('100');
        SaveToFile(defectFile);
      finally
        Free;
      end;
    defectOk := StrataReadDefectFile(defectFile, defectPoints, defectError);
    Check('a point without a fraction is refused', not defectOk);
    DeleteFile(defectFile);

    CheckStr('sizes read the way a person would', '350 MB',
             StrataBytesText(350393595));
    CheckStr('and a large one in GB', '1.1 GB', StrataBytesText(1113113881));

    if StrataDownloader = '' then
      WriteLn('  NOTE: neither curl nor wget is on the PATH, so the window '
              + 'cannot download datasets here')
    else
      WriteLn('  downloads would use ', StrataDownloader);

    WriteLn;
    WriteLn(Format('%d checks, %d failures', [Checks, Failures]));
    if Failures = 0 then WriteLn('PASSED') else WriteLn('FAILED');
  finally
    macro.Free;
    unknown.Free;
    ref.Free;
  end;
  if Failures > 0 then Halt(1);
end.
