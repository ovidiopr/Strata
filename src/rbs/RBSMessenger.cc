//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/RBSMessenger.cc
/// \brief The /strata/rbs/ commands.

#include "rbs/RBSMessenger.hh"

#include "rbs/RBSDetector.hh"
#include "run/StrataPaths.hh"

#include "G4UIcmdWithABool.hh"
#include "G4UIcmdWithADouble.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWithAString.hh"
#include "G4UIcommand.hh"
#include "G4UIcmdWithoutParameter.hh"
#include "G4UIdirectory.hh"
#include "G4UIparameter.hh"

#include <fstream>
#include <sstream>

//==============================================================================

RBSMessenger::RBSMessenger(RBSDetector* rbs)
        : G4UImessenger(), fRBS(rbs) {
    fRBSDir = new G4UIdirectory("/strata/rbs/");
    fRBSDir->SetGuidance("Rutherford backscattering spectrometry.");

    // The object is shared by every thread, so only the master sets it

    fEnableCmd = new G4UIcmdWithABool("/strata/rbs/enable", this);
    fEnableCmd->SetGuidance("Collect an RBS spectrum into h1[80].");
    fEnableCmd->SetGuidance("The yield is computed at every step of the");
    fEnableCmd->SetGuidance("projectile rather than waited for, so a useful");
    fEnableCmd->SetGuidance("spectrum needs thousands of ions, not 1e12.");
    fEnableCmd->SetParameterName("enable", true);
    fEnableCmd->SetDefaultValue(true);
    fEnableCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fEnableCmd->SetToBeBroadcasted(false);

    fAngleCmd = new G4UIcmdWithADoubleAndUnit("/strata/rbs/angle", this);
    fAngleCmd->SetGuidance("Scattering angle of the detector.");
    fAngleCmd->SetParameterName("angle", false);
    fAngleCmd->SetRange("angle>0.");
    fAngleCmd->SetDefaultUnit("deg");
    fAngleCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fAngleCmd->SetToBeBroadcasted(false);

    fSolidAngleCmd = new G4UIcmdWithADoubleAndUnit("/strata/rbs/solidAngle", this);
    fSolidAngleCmd->SetGuidance("Solid angle the detector subtends.");
    fSolidAngleCmd->SetParameterName("solidAngle", false);
    fSolidAngleCmd->SetRange("solidAngle>0.");
    fSolidAngleCmd->SetDefaultUnit("msr");
    fSolidAngleCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fSolidAngleCmd->SetToBeBroadcasted(false);

    fResolutionCmd = new G4UIcmdWithADoubleAndUnit("/strata/rbs/resolution", this);
    fResolutionCmd->SetGuidance("Energy resolution of the detector, FWHM.");
    fResolutionCmd->SetGuidance("Zero records the energy with no broadening.");
    fResolutionCmd->SetParameterName("resolution", false);
    fResolutionCmd->SetRange("resolution>=0.");
    fResolutionCmd->SetDefaultUnit("keV");
    fResolutionCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fResolutionCmd->SetToBeBroadcasted(false);

    fTiltCmd = new G4UIcmdWithADoubleAndUnit("/strata/rbs/tilt", this);
    fTiltCmd->SetGuidance("Tilt of the sample, beam to surface normal.");
    fTiltCmd->SetGuidance("Until it is given, the tilt is the angle of the beam.");
    fTiltCmd->SetParameterName("tilt", true);
    fTiltCmd->SetDefaultValue(0.);
    fTiltCmd->SetDefaultUnit("deg");
    fTiltCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fTiltCmd->SetToBeBroadcasted(false);

    fFollowBeamCmd = new G4UIcmdWithABool("/strata/rbs/followBeam", this);
    fFollowBeamCmd->SetGuidance("Take the tilt of the sample from the angle of the beam, as at the start.");
    fFollowBeamCmd->SetGuidance("/strata/rbs/tilt switches it off.");
    fFollowBeamCmd->SetParameterName("follow", true);
    fFollowBeamCmd->SetDefaultValue(true);
    fFollowBeamCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fFollowBeamCmd->SetToBeBroadcasted(false);

    fScreeningCmd = new G4UIcmdWithABool("/strata/rbs/screening", this);
    fScreeningCmd->SetGuidance("Apply Andersen's screening correction.");
    fScreeningCmd->SetGuidance("It matters below about 1 MeV and for heavy targets.");
    fScreeningCmd->SetParameterName("screening", true);
    fScreeningCmd->SetDefaultValue(true);
    fScreeningCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fScreeningCmd->SetToBeBroadcasted(false);

    fGeometryCmd = new G4UIcmdWithAString("/strata/rbs/geometry", this);
    fGeometryCmd->SetGuidance("Where the detector sits relative to the sample tilt.");
    fGeometryCmd->SetGuidance("IBM: beam, detector and surface normal in one plane.");
    fGeometryCmd->SetGuidance("Cornell: the detector out of the plane of beam and normal.");
    fGeometryCmd->SetParameterName("geometry", false);
    fGeometryCmd->SetCandidates("IBM Cornell");
    fGeometryCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fGeometryCmd->SetToBeBroadcasted(false);

    fDeadLayerCmd = new G4UIcommand("/strata/rbs/deadLayer", this);
    fDeadLayerCmd->SetGuidance("Dead layer in front of the detector, crossed head on.");
    fDeadLayerCmd->SetGuidance("A zero thickness removes it.");
    {
        auto* material = new G4UIparameter("material", 's', false);
        fDeadLayerCmd->SetParameter(material);
        auto* thickness = new G4UIparameter("thickness", 'd', false);
        thickness->SetParameterRange("thickness>=0.");
        fDeadLayerCmd->SetParameter(thickness);
        auto* unit = new G4UIparameter("unit", 's', true);
        unit->SetDefaultUnit("nm");
        fDeadLayerCmd->SetParameter(unit);
    }
    fDeadLayerCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fDeadLayerCmd->SetToBeBroadcasted(false);

    fResolutionSlopeCmd = new G4UIcmdWithADouble("/strata/rbs/resolutionSlope", this);
    fResolutionSlopeCmd->SetGuidance("Energy-dependent part of the resolution:");
    fResolutionSlopeCmd->SetGuidance("FWHM = resolution + slope*E.");
    fResolutionSlopeCmd->SetParameterName("slope", false);
    fResolutionSlopeCmd->SetRange("slope>=0.");
    fResolutionSlopeCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fResolutionSlopeCmd->SetToBeBroadcasted(false);

    fStragglingCmd = new G4UIcmdWithABool("/strata/rbs/straggling", this);
    fStragglingCmd->SetGuidance("Carry Bohr straggling along the exit path.");
    fStragglingCmd->SetParameterName("straggling", true);
    fStragglingCmd->SetDefaultValue(true);
    fStragglingCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fStragglingCmd->SetToBeBroadcasted(false);

    fIsotopesCmd = new G4UIcmdWithABool("/strata/rbs/isotopes", this);
    fIsotopesCmd->SetGuidance("Scatter from each isotope at its own mass,");
    fIsotopesCmd->SetGuidance("rather than from the element's mean mass.");
    fIsotopesCmd->SetParameterName("isotopes", true);
    fIsotopesCmd->SetDefaultValue(true);
    fIsotopesCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fIsotopesCmd->SetToBeBroadcasted(false);

    fCrossSectionDir = new G4UIdirectory("/strata/rbs/crossSection/");
    fCrossSectionDir->SetGuidance("Non-Rutherford cross-sections from R33 files (IBANDL, SigmaCalc).");

    fLoadCmd = new G4UIcommand("/strata/rbs/crossSection/load", this);
    fLoadCmd->SetGuidance("Use an R33 table for elastic scattering of its projectile on its target.");
    fLoadCmd->SetGuidance("The target is the file's unless given, e.g. O (every isotope) or 16O.");
    fLoadCmd->SetGuidance("Its ratio to Rutherford is used at the true scattering angle.");
    {
        auto* file = new G4UIparameter("file", 's', false);
        file->SetGuidance("R33 file, or ibandl:<folder>/<file> for a table installed with Strata; quote a path with spaces");
        fLoadCmd->SetParameter(file);
        auto* target = new G4UIparameter("target", 's', true);
        target->SetDefaultValue("");
        fLoadCmd->SetParameter(target);
    }
    fLoadCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fLoadCmd->SetToBeBroadcasted(false);

    fListCmd = new G4UIcmdWithoutParameter("/strata/rbs/crossSection/list", this);
    fListCmd->SetGuidance("Print the loaded cross-section tables.");
    fListCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fListCmd->SetToBeBroadcasted(false);

    fClearCmd = new G4UIcmdWithoutParameter("/strata/rbs/crossSection/clear", this);
    fClearCmd->SetGuidance("Discard every table: Rutherford everywhere.");
    fClearCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fClearCmd->SetToBeBroadcasted(false);

    fIbandlCmd = new G4UIcommand("/strata/rbs/crossSection/ibandl", this);
    fIbandlCmd->SetGuidance("Folder of the IBANDL tables that ibandl:<folder>/<file> refers to.");
    fIbandlCmd->SetGuidance("Without one, the tables installed with Strata (or STRATA_IBANDL) are used.");
    {
        auto* folder = new G4UIparameter("folder", 's', true);
        folder->SetGuidance("folder holding index.tsv; quote a path with spaces");
        folder->SetDefaultValue("");
        fIbandlCmd->SetParameter(folder);
    }
    fIbandlCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fIbandlCmd->SetToBeBroadcasted(false);
}

//==============================================================================

RBSMessenger::~RBSMessenger() {
    delete fEnableCmd;
    delete fAngleCmd;
    delete fSolidAngleCmd;
    delete fResolutionCmd;
    delete fTiltCmd;
    delete fFollowBeamCmd;
    delete fScreeningCmd;
    delete fGeometryCmd;
    delete fDeadLayerCmd;
    delete fResolutionSlopeCmd;
    delete fStragglingCmd;
    delete fIsotopesCmd;
    delete fLoadCmd;
    delete fListCmd;
    delete fClearCmd;
    delete fIbandlCmd;
    delete fCrossSectionDir;
    delete fRBSDir;
}

//==============================================================================

void RBSMessenger::SetNewValue(G4UIcommand* command, G4String newValue) {
    if (command == fEnableCmd)
        fRBS->SetEnabled(fEnableCmd->GetNewBoolValue(newValue));
    else if (command == fAngleCmd)
        fRBS->SetAngle(fAngleCmd->GetNewDoubleValue(newValue));
    else if (command == fSolidAngleCmd)
        fRBS->SetSolidAngle(fSolidAngleCmd->GetNewDoubleValue(newValue));
    else if (command == fResolutionCmd)
        fRBS->SetResolution(fResolutionCmd->GetNewDoubleValue(newValue));
    else if (command == fTiltCmd)
        fRBS->SetTilt(fTiltCmd->GetNewDoubleValue(newValue));
    else if (command == fFollowBeamCmd)
        fRBS->SetFollowBeam(fFollowBeamCmd->GetNewBoolValue(newValue));
    else if (command == fScreeningCmd)
        fRBS->SetScreening(fScreeningCmd->GetNewBoolValue(newValue));
    else if (command == fGeometryCmd)
        fRBS->SetGeometry(newValue == "Cornell" ? RBSDetector::kCornell : RBSDetector::kIBM);
    else if (command == fDeadLayerCmd) {
        G4String material, unit;
        G4double thickness = 0.;
        std::istringstream is(newValue);
        is >> material >> thickness >> unit;
        if (is.fail()) {
            G4ExceptionDescription ed;
            ed << "cannot read '" << newValue << "'; a material name has no blanks";
            command->CommandFailed(ed);
            return;
        }
        thickness *= G4UIcommand::ValueOf(unit);
        if (!fRBS->SetDeadLayer(material, thickness)) {
            G4ExceptionDescription ed;
            ed << "no material " << material << " for the dead layer";
            command->CommandFailed(ed);
        }
    }
    else if (command == fResolutionSlopeCmd)
        fRBS->SetResolutionSlope(fResolutionSlopeCmd->GetNewDoubleValue(newValue));
    else if (command == fStragglingCmd)
        fRBS->SetStraggling(fStragglingCmd->GetNewBoolValue(newValue));
    else if (command == fIsotopesCmd)
        fRBS->SetIsotopes(fIsotopesCmd->GetNewBoolValue(newValue));
    else if (command == fLoadCmd) {
        // The file may be quoted, the optional target follows it
        G4String file, target;
        std::string rest = newValue;
        const std::size_t start = rest.find_first_not_of(' ');
        if (start != std::string::npos && rest[start] == '"') {
            const std::size_t end = rest.find('"', start + 1);
            file = rest.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
            rest = (end == std::string::npos) ? "" : rest.substr(end + 1);
        } else {
            std::istringstream is(rest);
            is >> file;
            std::getline(is, rest);
        }
        std::istringstream is(rest);
        is >> target;
        if (target == "\"\"") target = "";
        G4String error;
        if (!fRBS->LoadCrossSection(file, target, error)) {
            G4ExceptionDescription ed;
            ed << error;
            command->CommandFailed(ed);
        } else {
            fRBS->ListCrossSections();
        }
    }
    else if (command == fListCmd)
        fRBS->ListCrossSections();
    else if (command == fClearCmd)
        fRBS->ClearCrossSections();
    else if (command == fIbandlCmd) {
        G4String folder = newValue;
        G4StrUtil::strip(folder);
        if (folder.size() >= 2 && folder.front() == '"' && folder.back() == '"')
            folder = folder.substr(1, folder.size() - 2);
        std::ifstream index(folder + "/index.tsv");
        if (!folder.empty() && !index) {
            G4ExceptionDescription ed;
            ed << "no IBANDL tables in " << folder << " (index.tsv is missing)";
            command->CommandFailed(ed);
            return;
        }
        StrataSetSharedFolder("ibandl", folder);
        const G4String used = StrataSharedFolder("ibandl");
        G4cout << "RBS: IBANDL tables " << (used.empty() ? G4String("not found") : "in " + used) << G4endl;
    }
}

//==============================================================================
