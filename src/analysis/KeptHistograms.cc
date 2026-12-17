//==============================================================================
//  Copies of histograms kept from one run to the next
//==============================================================================

#include "analysis/KeptHistograms.hh"

#include "analysis/HistoManager.hh"

#include "G4AnalysisManager.hh"
#include "G4ApplicationState.hh"
#include "G4Run.hh"
#include "G4RunManager.hh"
#include "G4UIcommand.hh"
#include "G4UIdirectory.hh"
#include "G4UIparameter.hh"
#include "G4ios.hh"

#include <cctype>
#include <fstream>
#include <sstream>

//==============================================================================

KeptHistograms& KeptHistograms::Instance() {
    static KeptHistograms instance;
    return instance;
}

G4bool KeptHistograms::Keep(G4int id, const std::string& label, std::string& error,
                            KeptH1* kept) {
    auto* am = G4AnalysisManager::Instance();
    if (id < 0 || id >= static_cast<G4int>(am->GetNofH1s()) || !StrataH1IsReal(id)) {
        error = "there is no histogram " + std::to_string(id);
        return false;
    }
    auto* h = am->GetH1(id, false);
    if (h == nullptr || !am->GetH1Activation(id)) {
        error = "h1[" + std::to_string(id) + "] is not active, so the last run did not fill it";
        return false;
    }

    const G4Run* run = G4RunManager::GetRunManager()->GetCurrentRun();
    if (run == nullptr) {
        error = "no run has been made yet";
        return false;
    }

    KeptH1 copy;
    copy.id = id;
    copy.runId = run->GetRunID();
    copy.label = label.empty() ? "run " + std::to_string(copy.runId) : label;
    copy.title = StrataH1TitleOf(id);
    copy.xUnit = StrataH1XUnitSymbol(id);
    copy.yLabel = StrataH1YLabel(id);
    copy.logX = StrataH1IsLogX(id);
    copy.entries = static_cast<G4double>(h->all_entries());

    // The same numbers strata_get_h1_data() returns: as Geant4 holds them, normalised
    const G4int bins = static_cast<G4int>(h->axis().bins());
    copy.centres.resize(bins);
    copy.heights.resize(bins);
    copy.errors.resize(bins);
    for (G4int i = 0; i < bins; ++i) {
        copy.centres[i] = h->axis().bin_center(i);
        copy.heights[i] = h->bin_height(i);
        copy.errors[i] = h->bin_error(i);
    }

    if (kept != nullptr) *kept = copy;

    std::lock_guard<std::mutex> lock(fMutex);
    for (auto& old : fCopies) {
        if (old.id == id && old.label == copy.label) {
            old = std::move(copy);
            return true;
        }
    }
    fCopies.push_back(std::move(copy));
    return true;
}

G4int KeptHistograms::Clear(G4int id) {
    std::lock_guard<std::mutex> lock(fMutex);
    const auto before = fCopies.size();
    if (id < 0) {
        fCopies.clear();
    } else {
        std::vector<KeptH1> rest;
        for (auto& c : fCopies)
            if (c.id != id) rest.push_back(std::move(c));
        fCopies.swap(rest);
    }
    return static_cast<G4int>(before - fCopies.size());
}

G4int KeptHistograms::Count() const {
    std::lock_guard<std::mutex> lock(fMutex);
    return static_cast<G4int>(fCopies.size());
}

G4bool KeptHistograms::Get(G4int index, KeptH1& out) const {
    std::lock_guard<std::mutex> lock(fMutex);
    if (index < 0 || index >= static_cast<G4int>(fCopies.size())) return false;
    out = fCopies[static_cast<std::size_t>(index)];
    return true;
}

std::string KeptHistograms::Write(const KeptH1& copy) {
    // Beside the analysis output: "rbs" and h1[80] kept as "aligned" give rbs_h1_80_aligned.txt
    std::string base = G4AnalysisManager::Instance()->GetFileName();
    const auto slash = base.find_last_of("/\\");
    const auto dot = base.find_last_of('.');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
        base.erase(dot);
    if (base.empty()) base = "strata";

    std::string safe;
    for (char ch : copy.label)
        safe += (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '.') ? ch : '_';

    const std::string name = base + "_h1_" + std::to_string(copy.id) + "_" + safe + ".txt";
    std::ofstream out(name);
    if (!out) return "";

    out << "# h1[" << copy.id << "] " << copy.title << ", kept as \"" << copy.label
        << "\" after run " << copy.runId << "\n";
    out << "# x" << (copy.logX ? " (log10)" : "")
        << (copy.xUnit.empty() ? "" : " [" + copy.xUnit + "]")
        << "\t" << copy.yLabel << "\terror\n";
    out.precision(10);
    for (std::size_t i = 0; i < copy.centres.size(); ++i)
        out << copy.centres[i] << "\t" << copy.heights[i] << "\t" << copy.errors[i] << "\n";
    return out ? name : "";
}

//==============================================================================

KeptHistogramsMessenger::KeptHistogramsMessenger() {
    fDir = new G4UIdirectory("/strata/analysis/h1/");
    fDir->SetGuidance("Copies of histograms kept from one run to the next.");

    fKeepCmd = new G4UIcommand("/strata/analysis/h1/keep", this);
    fKeepCmd->SetGuidance("Keep a copy of a histogram as the last run left it.");
    fKeepCmd->SetGuidance("The window draws the copies over the same histogram of later runs,");
    fKeepCmd->SetGuidance("and each copy is written beside the analysis output as");
    fKeepCmd->SetGuidance("<file>_h1_<id>_<label>.txt. A copy with the same id and label is");
    fKeepCmd->SetGuidance("replaced. Copies last until cleared or the engine stops.");
    auto* id = new G4UIparameter("id", 'i', false);
    id->SetGuidance("Histogram id");
    id->SetParameterRange("id>=0");
    fKeepCmd->SetParameter(id);
    auto* label = new G4UIparameter("label", 's', true);
    label->SetGuidance("Name of the copy, one word or in quotes (default: run <n>)");
    label->SetDefaultValue("");
    fKeepCmd->SetParameter(label);
    fKeepCmd->AvailableForStates(G4State_Idle);
    fKeepCmd->SetToBeBroadcasted(false);

    fClearCmd = new G4UIcommand("/strata/analysis/h1/clearKept", this);
    fClearCmd->SetGuidance("Remove the kept copies of one histogram, or all of them.");
    auto* which = new G4UIparameter("id", 'i', true);
    which->SetGuidance("Histogram id; omit, or -1, for every copy");
    which->SetDefaultValue(-1);
    fClearCmd->SetParameter(which);
    fClearCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    fClearCmd->SetToBeBroadcasted(false);
}

KeptHistogramsMessenger::~KeptHistogramsMessenger() {
    delete fKeepCmd;
    delete fClearCmd;
    delete fDir;
}

void KeptHistogramsMessenger::SetNewValue(G4UIcommand* command, G4String newValue) {
    std::istringstream in(newValue);
    G4int id = -1;
    in >> id;

    if (command == fClearCmd) {
        const G4int n = KeptHistograms::Instance().Clear(id);
        G4cout << "h1: " << n << " kept cop" << (n == 1 ? "y" : "ies") << " removed" << G4endl;
        return;
    }

    // The rest of the line is the label, without the quotes around it
    std::string label;
    std::getline(in, label);
    const auto first = label.find_first_not_of(" \t");
    label = (first == std::string::npos) ? "" : label.substr(first);
    while (!label.empty() && (label.back() == ' ' || label.back() == '\t')) label.pop_back();
    if (label.size() >= 2 && label.front() == '"' && label.back() == '"')
        label = label.substr(1, label.size() - 2);

    std::string error;
    KeptH1 copy;
    if (!KeptHistograms::Instance().Keep(id, label, error, &copy)) {
        G4ExceptionDescription ed;
        ed << "Cannot keep h1[" << id << "]: " << error;
        command->CommandFailed(ed);
        return;
    }

    const std::string file = KeptHistograms::Write(copy);
    G4cout << "h1[" << id << "] kept as \"" << copy.label << "\""
           << (file.empty() ? std::string(" (not written)") : ", written to " + file)
           << G4endl;
}
