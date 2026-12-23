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
/// \file Strata/src/StepMaxMessenger.cc
/// \brief Implementation of the StepMaxMessenger class
//
//
//==============================================================================
//==============================================================================

#include "physics/StepMaxMessenger.hh"

#include "physics/StepMax.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"

//==============================================================================

StepMaxMessenger::StepMaxMessenger(StepMax* stepM)
        : G4UImessenger(), fStepMax(stepM), fStepMaxCmd(nullptr) {
    fStepMaxCmd = new G4UIcmdWithADoubleAndUnit("/strata/stepMax", this);
    fStepMaxCmd->SetGuidance("Set max allowed step length.");
    fStepMaxCmd->SetGuidance("  0 removes the limit.");
    fStepMaxCmd->SetParameterName("mxStep", false);
    fStepMaxCmd->SetRange("mxStep>=0.");
    fStepMaxCmd->SetUnitCategory("Length");
}

//==============================================================================

StepMaxMessenger::~StepMaxMessenger() {
    delete fStepMaxCmd;
}

//==============================================================================

void StepMaxMessenger::SetNewValue(G4UIcommand* command, G4String newValue) {
    if (command == fStepMaxCmd) { fStepMax->SetMaxStep(G4UIcmdWithADoubleAndUnit::GetNewDoubleValue(newValue)); }
}

//==============================================================================
