//==============================================================================
//  Copies of histograms kept from one run to the next
//
//  /strata/analysis/h1/keep copies a histogram as the last run left it, so
//  that the runs of one session (aligned and random RBS, before and after an
//  irradiation) can be drawn together. The copies last until they are
//  cleared or the engine stops; they are not saved in configurations
//==============================================================================

#ifndef KeptHistograms_h
#define KeptHistograms_h 1

#include "globals.hh"

#include <mutex>
#include <string>
#include <vector>

#include "G4UImessenger.hh"

class G4UIcommand;
class G4UIdirectory;

/// One kept copy
struct KeptH1 {
    G4int id = -1;
    std::string label;
    std::string title;            // the histogram's title when it was kept
    std::string xUnit;            // the unit of its x axis, e.g. "keV"
    std::string yLabel;           // what its y axis counts
    G4bool logX = false;          // centres are log10 of the x value
    G4int runId = -1;             // the run it came from
    G4double entries = 0.;
    std::vector<G4double> centres;
    std::vector<G4double> heights;
    std::vector<G4double> errors;
};

class KeptHistograms {
public:
    static KeptHistograms& Instance();

    /// Copies h1[id] as it stands, replacing a copy with the same id and label; false and why if it cannot
    G4bool Keep(G4int id, const std::string& label, std::string& error, KeptH1* kept = nullptr);

    /// Removes the copies of one histogram, or all of them for id < 0; returns how many went
    G4int Clear(G4int id);

    G4int Count() const;
    G4bool Get(G4int index, KeptH1& out) const;

    /// Writes a copy beside the analysis output; returns the file name, empty if it failed
    static std::string Write(const KeptH1& copy);

private:
    KeptHistograms() = default;

    mutable std::mutex fMutex;
    std::vector<KeptH1> fCopies;
};

/// /strata/analysis/h1/keep and /strata/analysis/h1/clearKept
class KeptHistogramsMessenger : public G4UImessenger {
public:
    KeptHistogramsMessenger();
    ~KeptHistogramsMessenger() override;

    void SetNewValue(G4UIcommand*, G4String) override;

private:
    G4UIdirectory* fDir = nullptr;
    G4UIcommand* fKeepCmd = nullptr;
    G4UIcommand* fClearCmd = nullptr;
};

#endif
