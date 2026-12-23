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
/// \file Strata/src/EFieldSetup.cc
/// \brief Implementation of the EFieldSetup class
//
//
//
//   User Field class implementation.
//
//
//==============================================================================
//==============================================================================

#include "geometry/EFieldSetup.hh"
#include "geometry/EFieldMessenger.hh"

#include "G4UniformElectricField.hh"
#include "G4MagneticField.hh"
#include "G4FieldManager.hh"
#include "G4TransportationManager.hh"
#include "G4EquationOfMotion.hh"
#include "G4EqMagElectricField.hh"
#include "G4MagIntegratorStepper.hh"
#include "G4MagIntegratorDriver.hh"
#include "G4ChordFinder.hh"

#include "G4ExplicitEuler.hh"
#include "G4ImplicitEuler.hh"
#include "G4SimpleRunge.hh"
#include "G4SimpleHeum.hh"
#include "G4ClassicalRK4.hh"
#include "G4CashKarpRKF45.hh"

#include "G4SystemOfUnits.hh"

//==============================================================================

//  Constructors:

EFieldSetup::EFieldSetup()
        : fMinStep(0.010*mm),  // minimal step of 10 microns
          fFieldManager(nullptr),
          fChordFinder(0),
          fEquation(0),
          fEMfield(0),
          fElFieldValue(),
          fStepper(0),
          fIntgrDriver(0),
          fStepperType(4),    // ClassicalRK4, the default stepper
          fFieldMessenger(nullptr) {
    // No field until one is set: Geant4 would propagate every charged track
    // through a field of value zero, with other steps than without a field
    fEquation = new G4EqMagElectricField(fEMfield);

    fFieldManager = GetGlobalFieldManager();

    UpdateIntegrator();
    fFieldMessenger = new EFieldMessenger(this);
}

//==============================================================================

EFieldSetup::EFieldSetup(G4ThreeVector fieldVector)
        : fMinStep(0.010*mm),  // minimal step of 10 microns
          fFieldManager(0),
          fChordFinder(0),
          fEquation(0),
          fEMfield(0),
          fElFieldValue(),
          fStepper(0),
          fIntgrDriver(0),
          fStepperType(4),    // ClassicalRK4, the default stepper
          fFieldMessenger(nullptr) {
    fEMfield = new G4UniformElectricField(fieldVector);
    fEquation = new G4EqMagElectricField(fEMfield);

    fFieldManager = GetGlobalFieldManager();
    UpdateIntegrator();

    fFieldMessenger = new EFieldMessenger(this);
}

//==============================================================================

EFieldSetup::~EFieldSetup() {
    // G4cout << " EFieldSetup - dtor called. " << G4endl;

    // Delete the messenger first, to avoid messages to deleted classes!
    delete fFieldMessenger;
    fFieldMessenger = nullptr;

    delete fChordFinder;
    fChordFinder = nullptr;
    delete fStepper;
    fStepper = nullptr;
    delete fEquation;
    fEquation = nullptr;
    delete fEMfield;
    fEMfield = nullptr;
}

//==============================================================================

void EFieldSetup::UpdateIntegrator() {
    // Register this field to 'global' Field Manager and
    // Create Stepper and Chord Finder with predefined type, minstep (resp.)

    // It must be possible to call 'again' after an alternative stepper
    //   has been chosen, or other changes have been made
    assert(fEquation != nullptr);

    G4cout << " EFieldSetup: The minimal step is equal to "
           << fMinStep/mm << " mm" << G4endl;

    const G4bool inUse = fChordFinder != nullptr && fFieldManager->GetChordFinder() == fChordFinder;
    if (fChordFinder) {
        delete fChordFinder;
        fChordFinder = nullptr;
        // The chord-finder's destructor deletes the driver
        fIntgrDriver = nullptr;
    }

    // Currently driver does not 'own' stepper      ( 17.05.2017 J.A. )
    //  so this stepper is still a valid object after this

    if (fStepper) {
        delete fStepper;
        fStepper = nullptr;
    }

    // Create the new objects, in turn for all relevant classes
    CreateStepper();  // Note that this method deleted the existing Stepper!
    assert(fStepper != nullptr);

    if (fStepper) {
        fIntgrDriver = new G4MagInt_Driver(fMinStep,
                                           fStepper,
                                           fStepper->GetNumberOfVariables());
        if (fIntgrDriver) {
            fChordFinder = new G4ChordFinder(fIntgrDriver);
        }
    }

    // Without an electric field the manager is left to the magnetic one
    if (inUse || fEMfield != nullptr) fFieldManager->SetChordFinder(fChordFinder);
    if (fEMfield != nullptr) fFieldManager->SetDetectorField(fEMfield);
}

//==============================================================================

void EFieldSetup::CreateStepper() {
    // Deletes the existing stepper and creates a new one

    const G4int nvar = 8;

    auto oldStepper = fStepper;

    switch (fStepperType) {
        case 0:
            fStepper = new G4ExplicitEuler(fEquation, nvar);
            G4cout << "G4ExplicitEuler is calledS" << G4endl;
            break;
        case 1:
            fStepper = new G4ImplicitEuler(fEquation, nvar);
            G4cout << "G4ImplicitEuler is called" << G4endl;
            break;
        case 2:
            fStepper = new G4SimpleRunge(fEquation, nvar);
            G4cout << "G4SimpleRunge is called" << G4endl;
            break;
        case 3:
            fStepper = new G4SimpleHeum(fEquation, nvar);
            G4cout << "G4SimpleHeum is called" << G4endl;
            break;
        case 4:
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4ClassicalRK4 is called" << G4endl;
            break;
        case 5:
            fStepper = new G4CashKarpRKF45(fEquation, nvar);
            G4cout << "G4CashKarpRKF45 is called" << G4endl;
            break;
        case 6:
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4RKG3_Stepper does not work for an electric field; "
                   << "using G4ClassicalRK4 instead" << G4endl;
            break;
        case 7:
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4HelixExplicitEuler is not valid for an electric field; "
                   << "using G4ClassicalRK4 instead" << G4endl;
            break;
        case 8:
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4HelixImplicitEuler is not valid for an electric field; "
                   << "using G4ClassicalRK4 instead" << G4endl;
            break;
        case 9:
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4HelixSimpleRunge is not valid for an electric field; "
                   << "using G4ClassicalRK4 instead" << G4endl;
            break;
        default:  /* fStepper = 0; // Older code */
            fStepper = new G4ClassicalRK4(fEquation, nvar);
            G4cout << "G4ClassicalRK4 (default) is called" << G4endl;
            break;
    }

    delete oldStepper;
    // Now must make sure it is 'stripped' from the dependent object(s)

    // Always inform the (existing) driver about the new stepper
    if (fIntgrDriver)
        fIntgrDriver->RenewStepperAndAdjust(fStepper);
}

//==============================================================================

void EFieldSetup::SetFieldZValue(G4double fieldValue) {
    // Set the value of the Global Field to fieldValue along Z

    G4ThreeVector fieldVector(0.0, 0.0, fieldValue);

    SetFieldValue(fieldVector);
}

//==============================================================================

void EFieldSetup::SetFieldValue(G4ThreeVector fieldVector) {
    // Set the value of the Global Field value to fieldVector

    // Find the Field Manager for the global field
    G4FieldManager* fieldMgr = GetGlobalFieldManager();
    const G4bool inUse = fEMfield != nullptr && fieldMgr->GetDetectorField() == fEMfield;
    delete fEMfield;

    if (fieldVector != G4ThreeVector(0., 0., 0.)) {
        fEMfield = new G4UniformElectricField(fieldVector);
    } else {
        // Don't propagate if the new field's value is Zero
        fEMfield = nullptr;
    }
    fEquation->SetFieldObj(fEMfield);  // must now point to the new field
    if (fEMfield != nullptr) {
        fieldMgr->SetChordFinder(fChordFinder);
        fieldMgr->SetDetectorField(fEMfield);
    } else if (inUse) {
        fieldMgr->SetDetectorField(nullptr);
    }
}

//==============================================================================

G4FieldManager* EFieldSetup::GetGlobalFieldManager() {
//  Utility method

    return G4TransportationManager::GetTransportationManager()
            ->GetFieldManager();
}

//==============================================================================
