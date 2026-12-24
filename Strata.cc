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
/// \file Strata/Strata.cc
/// \brief Strata's main program
//
// 
//==============================================================================
//==============================================================================

#include <cstdlib>
#include <iostream>
#include <vector>
#include <string>
#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "G4Types.hh"

#ifdef G4MULTITHREADED
#include "G4MTRunManager.hh"
#else
#include "G4RunManager.hh"
#endif

#include "G4UImanager.hh"
#include "Randomize.hh"
#include "run/RandomSetup.hh"

#include "geometry/DetectorConstruction.hh"
#include "physics/PhysicsList.hh"
#include "source/PrimaryGeneratorAction.hh"

#include "run/ActionInitialization.hh"
#include "run/Run.hh"
#include "run/SteppingVerbose.hh"
#include "run/UnitTypos.hh"

#include "G4UIExecutive.hh"
#include "G4VisExecutive.hh"

//==============================================================================

namespace fs = std::filesystem;

// The folder of this executable, with links resolved
fs::path ExecutableDir(const char* argv0) {
    fs::path exe = argv0;
#if defined(_WIN32)
    wchar_t buf[MAX_PATH];
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH) > 0) exe = buf;
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) == 0) exe = buf.c_str();
#else
    exe = "/proc/self/exe";
#endif
    std::error_code ec;
    const fs::path real = fs::canonical(exe, ec);
    return (ec ? fs::absolute(argv0, ec) : real).parent_path();
}

// The macros folder: the working directory's first, then the installed one
fs::path MacrosDir(const char* argv0) {
    const fs::path exe = ExecutableDir(argv0);
    const fs::path candidates[] = {
        fs::current_path() / "macros",
        exe / "macros",                          // build tree, Windows
        exe / ".." / "Resources" / "macros",     // macOS bundle
        exe / ".." / "share" / "strata" / "macros",
        exe / ".." / ".." / "share" / "strata" / "macros"};  // Debian
    std::error_code ec;
    for (const auto& dir : candidates)
        if (fs::exists(dir / "vis.mac", ec)) return fs::weakly_canonical(dir, ec);
    return "macros";
}

#ifdef G4MULTITHREADED
// The number of threads of the command line is kept, whatever a macro asks for
class StrataRunManager : public G4MTRunManager {
public:
    void SetNumberOfThreads(G4int n) override {
        if (fFixed && n != GetNumberOfThreads())
            G4cout << "Strata: /run/numberOfThreads " << n << " is ignored, -n "
                   << GetNumberOfThreads() << " was given" << G4endl;
        else
            G4MTRunManager::SetNumberOfThreads(n);
    }
    void FixNumberOfThreads(G4int n) {
        G4MTRunManager::SetNumberOfThreads(n);
        fFixed = true;
    }
    // In an interactive session a target that cannot be built is only
    // reported, and can be completed; in batch it ends the macro
    void KeepSession() { fKeepSession = true; }
    void Initialize() override {
        if (!fKeepSession) {
            G4MTRunManager::Initialize();
            return;
        }
        try {
            G4MTRunManager::Initialize();
        } catch (const TargetNotReady& e) {
            G4cerr << "Strata: /run/initialize: " << e.what() << G4endl;
        }
    }

private:
    G4bool fFixed = false;
    G4bool fKeepSession = false;
};
#endif

int main(int argc, char** argv) {
    enum mode_states {readMacros, readThreads};

    std::vector<G4String> macroFiles;
    G4int numThreads = 0;
    G4bool graphicalMode = false;
    G4bool batchVis = false;

    std::vector<G4String> args;
    args.assign(argv, argv + argc);

    std::string help_msg("Usage: " + args[0] + " [-h|--help] [-g]" +
#ifdef G4MULTITHREADED
                         " [-n Threads]" +
#endif
                         " [-v] [file.mac ...]\n" +
                         "            -h --> Show this message.\n" +
                         "            -g --> Graphical (interactive) mode.\n" +
                         "            -v --> Build the visualisation manager in batch mode,\n"
                         "                   so a macro can write a picture with a\n"
                         "                   file-based driver (VRML2FILE, HepRepFile,\n"
                         "                   RayTracer, ...) without opening a window.\n" +
#ifdef G4MULTITHREADED
                         "            -n --> Number of threads, also when a macro sets another.\n" +
#endif
                         "                   All other arguments are interpreted as macro files.\n"
                         "The exit status is 0 when every macro ran to its end, 1 when one was not\n"
                         "found or stopped at a command, and 2 when the arguments are wrong.\n");

    const auto wrongUse = [&help_msg](const std::string& what) {
        std::cerr << "Strata: " << what << "\n\n" << help_msg << std::endl;
        return 2;
    };

    // Now remove first element (exe name)
    args.erase (args.begin());

    G4int mode = readMacros;
    for (const auto& arg : args) {
        // Detecting new read mode (if it is a valid -key)
        if (mode == readMacros && (arg == "-h" || arg == "--help")) {
            std::cout << help_msg << std::endl;
            return 0;
        }

        if (mode == readMacros && arg == "-g") {
            graphicalMode = true;
            mode = readMacros;
            continue;
        }

        if (mode == readMacros && arg == "-v") {
            batchVis = true;
            mode = readMacros;
            continue;
        }

#ifdef G4MULTITHREADED
        if (mode == readMacros && arg == "-n") {
            mode = readThreads;
            continue;
        }

        if (mode == readThreads) {
            // At most four digits, so nothing overflows
            if (arg.empty() || arg.size() > 4 || arg.find_first_not_of("0123456789") != std::string::npos
                || std::atoi(arg.c_str()) == 0)
                return wrongUse("-n needs a number of threads, not '" + arg + "'");
            numThreads = std::atoi(arg.c_str());
            mode = readMacros;
            continue;
        }
#endif

        if (!arg.empty() && arg[0] == '-') return wrongUse("unknown option " + arg);

        // If nothing else, then the argument is the name of a macro file
        macroFiles.push_back(arg);
        std::cout << arg << "\n";
    }

    if (mode == readThreads) return wrongUse("-n needs a number of threads");

    // If no macro name was provided, set an interactive session
    if (macroFiles.empty())
        graphicalMode = true;

    // Detect interactive mode and define UI session
    G4UIExecutive* ui = nullptr;
    if (graphicalMode)
        ui = new G4UIExecutive(argc, argv);

    // The generator and the seeds
    RandomSetup::Instance()->Apply();

    // Verbose output class
    G4VSteppingVerbose::SetInstance(new SteppingVerbose);

    // Construct the default run manager
#ifdef G4MULTITHREADED
    auto* runManager = new StrataRunManager;
    if (numThreads > 0)
        runManager->FixNumberOfThreads(numThreads);
    else
        runManager->SetNumberOfThreads(std::min(G4Threading::G4GetNumberOfCores(), 4));
    G4cout << "===== Strata is started with "
           << runManager->GetNumberOfThreads() << " threads =====" << G4endl;
#else
    auto* runManager = new G4RunManager;
#endif

#ifdef G4MULTITHREADED
    if (ui) runManager->KeepSession();
#endif

    UnitTypos::Install();

    // Set mandatory initialization classes
    auto* detector = new DetectorConstruction();
    auto* physics = new PhysicsList();

    runManager->SetUserInitialization(detector);
    runManager->SetUserInitialization(physics);

    // Set user action classes
    runManager->SetUserInitialization(new ActionInitialization(detector));

    int status = 0;

    // Initialize visualization
    G4VisManager* visManager = nullptr;

    // Get the pointer to the User Interface manager
    G4UImanager* UImanager = G4UImanager::GetUIpointer();

    // A macro is the one in the working directory, or else in its 'macros'
    // directory or in the installed one
    const fs::path macros = MacrosDir(argv[0]);
    const std::string visInit = (macros / "vis_init.mac").string();
    const std::string vis = (macros / "vis.mac").string();
#if defined(_WIN32)
    UImanager->SetMacroSearchPath(".:macros");  // ':' separates the entries
#else
    UImanager->SetMacroSearchPath(".:macros:" + macros.string());
#endif
    UImanager->ParseMacroSearchPath();
    // The visualisation manager is what makes /vis commands work at all
    if (ui || batchVis) {
        visManager = new G4VisExecutive;
        visManager->Initialize();
    }

    if (ui) {
        // Interactive mode
        if (macroFiles.empty()) {
            UImanager->ExecuteMacroFile(visInit.c_str());
            UImanager->ExecuteMacroFile(vis.c_str());
        } else {
            // Initialize before calling the gui
            G4String command = "/control/execute ";
            for (const auto& fileName : macroFiles) {
                UImanager->ApplyCommand(command + fileName);
            }
            // Now load the visualization config
            UImanager->ExecuteMacroFile(vis.c_str());
        }
        ui->SessionStart();
        delete ui;
    } else {
        // Batch mode.  A macro may prepare what the next one needs, so the first
        // that fails is the last
        G4String command = "/control/execute ";
        for (const auto& fileName : macroFiles) {
            try {
                if (UImanager->ApplyCommand(command + fileName) == fCommandSucceeded) continue;
            } catch (const TargetNotReady& e) {
                G4cerr << "Strata: /run/initialize: " << e.what() << G4endl;
            }
            G4cerr << "Strata: " << fileName << " did not run to its end" << G4endl;
            status = 1;
            break;
        }
    }

    // Job termination
    delete visManager;
    delete runManager;
    return status;
}

//==============================================================================
