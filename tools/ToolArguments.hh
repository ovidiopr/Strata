//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/tools/ToolArguments.hh
/// \brief Numbers of a command line: all of the word, or nothing.

#ifndef ToolArguments_h
#define ToolArguments_h 1

#include <cmath>
#include <cstdlib>
#include <string>

/// False, with aValue as it was, when the word is not a finite number
inline bool ReadNumber(const std::string& aWord, double& aValue) {
    char* end = nullptr;
    const double value = std::strtod(aWord.c_str(), &end);
    if (end == aWord.c_str() || *end != '\0' || !std::isfinite(value)) return false;
    aValue = value;
    return true;
}

/// The same for a whole number of a sensible size
inline bool ReadNumber(const std::string& aWord, int& aValue) {
    double value = 0.;
    if (!ReadNumber(aWord, value) || value != std::floor(value) || std::fabs(value) > 1e6) return false;
    aValue = static_cast<int>(value);
    return true;
}

#endif
