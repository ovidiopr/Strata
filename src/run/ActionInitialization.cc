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
//
/// \file Strata/src/ActionInitialization.cc
/// \brief Implementation of the ActionInitialization class

#include "run/ActionInitialization.hh"
#include "geometry/DetectorConstruction.hh"
#include "source/PrimaryGeneratorAction.hh"
#include "run/RunAction.hh"
#include "run/EventAction.hh"
#include "run/TrackingAction.hh"
#include "run/SteppingAction.hh"
#include "run/StackingAction.hh"
#include "run/SteppingVerbose.hh"
#include "run/UnitTypos.hh"

//==============================================================================

ActionInitialization::ActionInitialization(DetectorConstruction* det)
        : G4VUserActionInitialization(), fDetector(det) {}

//==============================================================================

ActionInitialization::~ActionInitialization() = default;

//==============================================================================

void ActionInitialization::BuildForMaster() const {
    SetUserAction(new RunAction(fDetector));
}

//==============================================================================

void ActionInitialization::Build() const {
    UnitTypos::Install();          // runs in each worker, before the commands of the master

    auto* primary = new PrimaryGeneratorAction(fDetector);
    SetUserAction(primary);

    auto* runaction = new RunAction(fDetector, primary);
    SetUserAction(runaction);

    auto* eventaction = new EventAction();
    SetUserAction(eventaction);

    SetUserAction(new TrackingAction(fDetector, eventaction, runaction));

    SetUserAction(new SteppingAction(fDetector, eventaction, runaction));

    SetUserAction(new StackingAction(eventaction));
}

//==============================================================================

G4VSteppingVerbose* ActionInitialization::InitializeSteppingVerbose() const {
    return new SteppingVerbose();
}

//==============================================================================
