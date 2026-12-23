//
// ********************************************************************
// * License and Disclaimer                                           *
// *                                                                  *
// * The  Geant4 software  is  copyright of the Copyright Holders  of *
// * the Geant4 Collaboration.  It is provided  under  the terms  and *
// * conditions of the Geant4 Software License,  included in the file *
// * LICENSE and available at  http://cern.ch/geant4/license .  These *
// * include a list of copyright holders.                             *
// *                                                                  *
// * Neither the authors of this software system, nor their employing *
// * institutes,nor the agencies providing financial support for this *
// * work  make  any representation or  warranty, express or implied, *
// * regarding  this  software system or assume any liability for its *
// * use.  Please see the license in the file  LICENSE  and URL above *
// * for the full disclaimer and the limitation of liability.         *
// *                                                                  *
// * This  code  implementation is the result of  the  scientific and *
// * technical work of the GEANT4 collaboration.                      *
// * By using,  copying,  modifying or  distributing the software (or *
// * any work based  on the software)  you  agree  to acknowledge its *
// * use  in  resulting  scientific  publications,  and indicate your *
// * acceptance of all terms of the Geant4 Software license.          *
// ********************************************************************
//
/// \file Strata/include/DetectorMessenger.hh
/// \brief Definition of the DetectorMessenger class
//
//
//==============================================================================
//==============================================================================

#ifndef DetectorMessenger_h
#define DetectorMessenger_h 1

#include "globals.hh"
#include "G4UImessenger.hh"

class DetectorConstruction;
class G4UIdirectory;
class G4UIcommand;
class G4UIcmdWithAString;
class G4UIcmdWithAnInteger;
class G4UIcmdWithADoubleAndUnit;

//==============================================================================

class DetectorMessenger : public G4UImessenger {
public:

    DetectorMessenger(DetectorConstruction*);
    virtual ~DetectorMessenger();
    virtual void SetNewValue(G4UIcommand*, G4String);

private:
    // Fails the command when the index is not a layer of the current stack
    G4bool LayerInStack(G4UIcommand* command, G4int index);
    G4bool VoxelDefined(G4UIcommand* command, G4int index);
    static void UnknownMaterial(G4UIcommand* command, const G4String& name);


    DetectorConstruction* fDetector;

    G4UIdirectory* fTestemDir;
    G4UIdirectory* fDetDir;
    G4UIcmdWithAString* fMaterCmd;
    G4UIcmdWithAString* fWMaterCmd;
    G4UIcmdWithADoubleAndUnit* fTargetTempCmd;
    G4UIcmdWithADoubleAndUnit* fSizeXCmd;
    G4UIcmdWithADoubleAndUnit* fSizeYZCmd;
    G4UIcmdWithADoubleAndUnit* fMagFieldCmd;

    G4UIcmdWithAnInteger* fLayNbCmd;
    G4UIcommand* fLayThickCmd;
    G4UIcommand* fLayMatCmd;
    G4UIcommand* fCrystalCmd;
    G4UIcommand* fCrystalTurnCmd;
    G4UIcommand* fDefectCmd;
    G4UIcommand* fDefectFileCmd;
    G4UIcommand* fDefectDamageCmd;
    G4UIcmdWithAnInteger* fDefectClearCmd;

    G4UIcmdWithAnInteger* fVoxNbCmd;
    G4UIcommand* fVoxDefCmd;
    G4UIcommand* fVoxPosiCmd;

};

//==============================================================================

#endif

