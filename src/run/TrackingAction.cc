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
/// \file Strata/src/TrackingAction.cc
/// \brief Implementation of the TrackingAction class
//
//
//==============================================================================
//==============================================================================

#include "run/TrackingAction.hh"

#include "geometry/DetectorConstruction.hh"
#include "run/Run.hh"
#include "run/EventAction.hh"
#include "run/RunAction.hh"
#include "analysis/HistoManager.hh"

#include "G4RunManager.hh"
#include "G4Step.hh"
#include "G4Track.hh"
#include "G4DynamicParticle.hh"
#include "G4PrimaryParticle.hh"
#include "G4Gamma.hh"
#include "G4Neutron.hh"
#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

//==============================================================================


// The run action is still taken so that ActionInitialization can hand the
// same three objects to every user action, but nothing here needs it.
TrackingAction::TrackingAction(DetectorConstruction* det, EventAction* EvAct,
                               RunAction*)
        : G4UserTrackingAction(),
          fDetector(det),
          fEventAction(EvAct) {
    fXstartAbs = fXendAbs = fPrimaryCharge = fDirX = 0.0;
}

//==============================================================================

TrackingAction::~TrackingAction() = default;

//==============================================================================

void TrackingAction::PreUserTrackingAction(const G4Track* aTrack) {
    // Some initialisations
    if (aTrack->GetTrackID() == 1 && aTrack->GetCurrentStepNumber() == 0) {
        fXstartAbs = -fDetector->GetMultiLayerSizeX()/2.;
        fXendAbs = fDetector->GetMultiLayerSizeX()/2.;
        fPrimaryCharge = aTrack->GetDefinition()->GetPDGCharge();
        fDirX = aTrack->GetMomentumDirection().x();
        // The charge state given to the gun, for the first step too: the
        // first step through vacuum can cross the whole field region
        auto* dp = const_cast<G4DynamicParticle*>(aTrack->GetDynamicParticle());
        const G4PrimaryParticle* primary = dp->GetPrimaryParticle();
        if (primary != nullptr) dp->SetCharge(primary->GetCharge());
    }
}

//==============================================================================

void TrackingAction::PostUserTrackingAction(const G4Track* aTrack) {
    // Set aside, not finished: channeling does so at every step in a crystal
    const G4TrackStatus status = aTrack->GetTrackStatus();
    if (status == fSuspend || status == fSuspendAndWait) return;

    G4AnalysisManager* analysisManager = G4AnalysisManager::Instance();

    Run* run = static_cast<Run*>(
            G4RunManager::GetRunManager()->GetNonConstCurrentRun());

    const G4ThreeVector& position = aTrack->GetPosition();
    G4double charge = aTrack->GetDefinition()->GetPDGCharge();
    G4double energy = aTrack->GetKineticEnergy();

    G4bool transmit = (((fDirX >= 0.0 && position.x() >= fXendAbs) ||
                        (fDirX < 0.0 && position.x() <= fXstartAbs))
                       && energy > 0.0);
    G4bool reflect = (((fDirX >= 0.0 && position.x() <= fXstartAbs) ||
                       (fDirX < 0.0 && position.x() <= fXendAbs))
                      && energy > 0.0);
    // Whatever else leaves the world does it past the ends of the layers
    const G4StepPoint* last = (aTrack->GetStep() != nullptr) ? aTrack->GetStep()->GetPostStepPoint() : nullptr;
    const G4bool side = !transmit && !reflect && energy > 0.0
                        && last != nullptr && last->GetStepStatus() == fWorldBoundary;
    G4bool notabsor = (transmit || reflect || side);

    // Projected range of the primary, if it stays in the target
    if (aTrack->GetTrackID() == 1 && !notabsor) {
        const G4double x = position.x() + 0.5*fDetector->GetMultiLayerSizeX();
        if (x > 0.0 && x < fDetector->GetMultiLayerSizeX()) {
            run->AddProjRange(x);
            fEventAction->SetProjRange(x);
        }
    }

    // transmitted + reflected particles counter
    G4int flag = 0;
    if (charge == fPrimaryCharge) flag = 1;
    if (aTrack->GetTrackID() == 1) flag = 2;
    if (transmit) fEventAction->SetTransmitFlag(flag);
    if (reflect) fEventAction->SetReflectFlag(flag);
    if (side && aTrack->GetTrackID() == 1) run->CountSide();

    // Histograms: a track is counted in every group it belongs to
    const G4ParticleDefinition* particle = aTrack->GetDefinition();
    const G4bool charged = (charge != 0.);
    const G4bool electron = StrataIsElectron(particle);
    const G4bool ion = StrataIsIon(particle);

    // The first id of each group: energy, fluence, space angle and projected angle follow it
    G4int blocks[3];
    G4int nBlocks = 0;
    if (transmit) {
        if (charged) {
            blocks[nBlocks++] = 20;
            if (electron) blocks[nBlocks++] = kStrataH1ElectronTransmitted;
            else if (ion) blocks[nBlocks++] = kStrataH1IonTransmitted;
        } else {
            blocks[nBlocks++] = kStrataH1NeutralTransmitted;
            if (particle == G4Gamma::Gamma()) blocks[nBlocks++] = 30;
            else if (particle == G4Neutron::Neutron())
                blocks[nBlocks++] = kStrataH1NeutronTransmitted;
        }
    } else if (reflect) {
        if (charged) {
            blocks[nBlocks++] = 40;
            if (electron) blocks[nBlocks++] = kStrataH1ElectronReflected;
            else if (ion) blocks[nBlocks++] = kStrataH1IonReflected;
        } else {
            blocks[nBlocks++] = kStrataH1NeutralReflected;
            if (particle == G4Gamma::Gamma()) blocks[nBlocks++] = 50;
            else if (particle == G4Neutron::Neutron())
                blocks[nBlocks++] = kStrataH1NeutronReflected;
        }
    }

    // Energy spectrum at exit
    for (G4int b = 0; b < nBlocks; ++b)
        analysisManager->FillH1(blocks[b], energy);

    // Energy leakage
    if (notabsor) {
        G4int trackID = aTrack->GetTrackID();
        G4int index = 0;
        if (trackID > 1) index = 1;    //primary=0, secondaries=1, either through the sides=2
        if (side) index = 2;
        G4double eleak = aTrack->GetKineticEnergy();
        if ((aTrack->GetDefinition() == G4Positron::Positron()) && (trackID > 1))
            eleak += 2*electron_mass_c2;
        run->AddEnergyLeak(eleak, index);
    }

    const G4ThreeVector& direction = aTrack->GetMomentumDirection();
    const G4double theta = std::acos(direction.x());
    for (G4int b = 0; b < nBlocks; ++b) {
        if (theta <= 0.0) break;
        // Space angle at exit, dN/dOmega: the width is in radians, so per steradian in any unit
        G4int id = blocks[b] + 2;
        G4double dteta = StrataH1WidthAt(id, theta);
        analysisManager->FillH1(id, theta, 1./(twopi*std::sin(theta)*dteta));

        // Energy fluence at exit : dE(MeV)/dOmega
        id = blocks[b] + 1;
        dteta = StrataH1WidthAt(id, theta);
        G4double weight = 1./(twopi*std::sin(theta)*dteta);
        weight *= (energy/MeV);
        analysisManager->FillH1(id, theta, weight);
    }

    // Projected angles distribution at exit
    if (direction.x() != 0.0) {
        const G4double tetY = std::atan(direction.y()/std::fabs(direction.x()));
        const G4double tetZ = std::atan(direction.z()/std::fabs(direction.x()));
        for (G4int b = 0; b < nBlocks; ++b) {
            analysisManager->FillH1(blocks[b] + 3, tetY);
            analysisManager->FillH1(blocks[b] + 3, tetZ);
        }
        if (transmit && (flag == 2) && nBlocks > 0) {
            run->AddMscProjTheta(tetY);
            run->AddMscProjTheta(tetZ);
        }
    }

    // Projected position and radius at exit, of charged particles
    if (transmit && charged) {
        const G4double y = position.y(), z = position.z();
        const G4double r = std::sqrt(y*y + z*z);
        for (G4int b = 0; b < nBlocks; ++b) {
            analysisManager->FillH1(blocks[b] + 4, y);
            analysisManager->FillH1(blocks[b] + 4, z);
            analysisManager->FillH1(blocks[b] + 5, r);
        }
    }

    // Depth where the charged secondaries of the primary that leave the target
    // were created, and the e-/e+ and ions among them.  StackingAction fills
    // the same for all of them
    if (aTrack->GetParentID() == 1 && charged && notabsor) {
        const G4double depth = aTrack->GetVertexPosition().x() + 0.5*fDetector->GetMultiLayerSizeX();
        analysisManager->FillH1(16, depth);
        const G4int id = electron ? kStrataH1ElectronVertex : (ion ? kStrataH1IonVertex : 0);
        if (id > 0) analysisManager->FillH1(id + 1, depth);
    }
}

//==============================================================================
