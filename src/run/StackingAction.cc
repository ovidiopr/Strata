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
/// \file Strata/src/StackingAction.cc
/// \brief Implementation of the StackingAction class
//
//
//==============================================================================
//==============================================================================

#include "run/StackingAction.hh"

#include "run/Run.hh"
#include "run/EventAction.hh"
#include "analysis/HistoManager.hh"
#include "geometry/DetectorConstruction.hh"
#include "analysis/DamageCalculator.hh"
#include "run/StackingMessenger.hh"

#include "G4RunManager.hh"
#include "G4Track.hh"
#include "G4Neutron.hh"
#include "G4EmSecondaryParticleType.hh"

#include <algorithm>

//==============================================================================

StackingAction::StackingAction(EventAction* EA)
        : G4UserStackingAction(), fEventAction(EA) {
    fStackMessenger = new StackingMessenger(this);
}

//==============================================================================

StackingAction::~StackingAction() {
    delete fStackMessenger;
}

//==============================================================================

// All the energy of the secondary stays where it is born
void StackingAction::RecordHere(const G4Track* aTrack, Run* aRun, const DetectorConstruction* aDetector) {
    const G4ThreeVector& where = aTrack->GetPosition();
    const G4double depth = where.x() + 0.5*aDetector->GetMultiLayerSizeX();
    G4Material* material = aDetector->GetDamage()->MaterialAtDepth(depth);
    if (material == nullptr) return;

    const G4ParticleDefinition* particle = aTrack->GetDefinition();
    const G4double energy = aTrack->GetKineticEnergy();
    G4double niel = 0.;
    if (StrataIsIon(particle))
        niel = energy*fPartition.PartitionNIEL(std::max(1, particle->GetAtomicNumber()),
                                               std::max(1, particle->GetAtomicMass()), material, energy);

    fEventAction->AddEnergy(energy);
    fEventAction->AddNIELEnergy(niel);
    G4AnalysisManager* analysisManager = G4AnalysisManager::Instance();
    analysisManager->FillH1(1, depth, energy - niel);
    analysisManager->FillH1(2, depth, niel);

    for (G4int j = 0; j < aDetector->GetVoxelNumber(); ++j) {
        if (aDetector->GetLogicalVoxel(j) == nullptr) continue;
        if (where.x() >= aDetector->GetVoxelXmin(j) && where.x() <= aDetector->GetVoxelXmax(j)
            && where.y() >= aDetector->GetVoxelYmin(j) && where.y() <= aDetector->GetVoxelYmax(j)
            && where.z() >= aDetector->GetVoxelZmin(j) && where.z() <= aDetector->GetVoxelZmax(j)) {
            aRun->FillVoxelEdep(j, energy);
            break;
        }
    }
}

//==============================================================================

G4ClassificationOfNewTrack
StackingAction::ClassifyNewTrack(const G4Track* aTrack) {
    G4AnalysisManager* analysisManager = G4AnalysisManager::Instance();

    //keep primary particle
    if (aTrack->GetParentID() == 0) { return fUrgent; }

    G4int procID = aTrack->GetCreatorProcess()->GetProcessSubType();
    G4int modelID = aTrack->GetCreatorModelID();

    //count secondary particles
    Run* run = static_cast<Run*>(
            G4RunManager::GetRunManager()->GetNonConstCurrentRun());
    run->CountParticles(aTrack->GetDefinition());

    // A recoil nucleus starts a cascade
    const auto* detector = static_cast<const DetectorConstruction*>(
            G4RunManager::GetRunManager()->GetUserDetectorConstruction());
    if (detector != nullptr) detector->GetDamage()->AccumulateRecoil(aTrack);

    //
    //energy spectrum of secondaries
    //
    G4double energy = aTrack->GetKineticEnergy();
    G4double charge = aTrack->GetDefinition()->GetPDGCharge();

    if (charge != 0.) {
        analysisManager->FillH1(11, energy);
        analysisManager->FillH1(13, energy);
        // and again among the e-/e+ or the ions
        G4int id = StrataIsElectron(aTrack->GetDefinition()) ? kStrataH1ElectronBorn
                 : (StrataIsIon(aTrack->GetDefinition()) ? kStrataH1IonBorn : 0);
        if (id > 0) {
            analysisManager->FillH1(id, energy);
            analysisManager->FillH1(id + 1, energy);
        }
        // Depth where the primary's own secondaries are created
        if (aTrack->GetParentID() == 1 && detector != nullptr) {
            const G4double depth = aTrack->GetPosition().x() + 0.5*detector->GetMultiLayerSizeX();
            analysisManager->FillH1(15, depth);
            const G4int vertex = StrataIsElectron(aTrack->GetDefinition()) ? kStrataH1ElectronVertex
                               : (StrataIsIon(aTrack->GetDefinition()) ? kStrataH1IonVertex : 0);
            if (vertex > 0) analysisManager->FillH1(vertex, depth);
        }
        if (procID >= 51 && procID <= 65) {
            analysisManager->FillH1(68, energy);
            analysisManager->FillH1(70, energy);
        } else if (_AugerElectron == modelID) {
            analysisManager->FillH1(60, energy);
            analysisManager->FillH1(62, energy);
        } else if (_ePIXE == modelID) {
            analysisManager->FillH1(64, energy);
            analysisManager->FillH1(66, energy);
        }
    }

    // Neutrons have their own pair; 12 and 14 are photons only
    if (aTrack->GetDefinition() == G4Neutron::Neutron()) {
        analysisManager->FillH1(kStrataH1NeutronBorn, energy);
        analysisManager->FillH1(kStrataH1NeutronBornLog, energy);
    }

    if (aTrack->GetDefinition() == G4Gamma::Gamma()) {
        analysisManager->FillH1(12, energy);
        analysisManager->FillH1(14, energy);
        if (procID >= 51 && procID <= 65) {
            analysisManager->FillH1(69, energy);
            analysisManager->FillH1(71, energy);
        } else if (_Fluorescence == modelID) {
            analysisManager->FillH1(61, energy);
            analysisManager->FillH1(63, energy);
        } else if (_GammaPIXE == modelID) {
            analysisManager->FillH1(65, energy);
            analysisManager->FillH1(67, energy);
        }
    }

    //stack or delete secondaries
    G4ClassificationOfNewTrack status = fUrgent;
    if (0 < fKillSecondary) {
        if (fKillSecondary == 1 && detector != nullptr) RecordHere(aTrack, run, detector);
        status = fKill;
    }

    return status;
}

//==============================================================================
