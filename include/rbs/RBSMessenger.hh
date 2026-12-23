//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/include/RBSMessenger.hh
/// \brief The /strata/rbs/ commands.

#ifndef RBSMessenger_h
#define RBSMessenger_h 1

#include "G4UImessenger.hh"
#include "globals.hh"

class RBSDetector;
class G4UIdirectory;
class G4UIcmdWithABool;
class G4UIcmdWithADouble;
class G4UIcmdWithADoubleAndUnit;
class G4UIcmdWithAString;
class G4UIcommand;
class G4UIcmdWithoutParameter;

//==============================================================================

class RBSMessenger : public G4UImessenger {
public:
    explicit RBSMessenger(RBSDetector*);
    ~RBSMessenger() override;

    void SetNewValue(G4UIcommand*, G4String) override;

private:
    RBSDetector* fRBS;

    G4UIdirectory*             fRBSDir;
    G4UIcmdWithABool*          fEnableCmd;
    G4UIcmdWithADoubleAndUnit* fAngleCmd;
    G4UIcmdWithADoubleAndUnit* fSolidAngleCmd;
    G4UIcmdWithADoubleAndUnit* fResolutionCmd;
    G4UIcmdWithADoubleAndUnit* fTiltCmd;
    G4UIcmdWithABool*          fFollowBeamCmd;
    G4UIcmdWithABool*          fScreeningCmd;
    G4UIcmdWithAString*        fGeometryCmd;
    G4UIcommand*               fDeadLayerCmd;
    G4UIcmdWithADouble*        fResolutionSlopeCmd;
    G4UIcmdWithABool*          fStragglingCmd;
    G4UIcmdWithABool*          fIsotopesCmd;
    G4UIdirectory*             fCrossSectionDir;
    G4UIcommand*               fLoadCmd;
    G4UIcmdWithoutParameter*   fListCmd;
    G4UIcmdWithoutParameter*   fClearCmd;
    G4UIcommand*               fIbandlCmd;
};

//==============================================================================

#endif
