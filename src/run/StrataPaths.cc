//==============================================================================
/// \file Strata/src/StrataPaths.cc
/// \brief Implementation of the folder lookup
//==============================================================================

#include "run/StrataPaths.hh"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace {

std::mutex gOverrideMutex;
std::map<std::string, std::string> gOverrides;

// Folder of the running program
fs::path ProgramDir() {
#if defined(_WIN32)
    std::vector<wchar_t> buffer(32768);
    const DWORD n = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (n == 0 || n >= buffer.size()) return {};
    return fs::path(std::wstring(buffer.data(), n)).parent_path();
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size + 1, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) return {};
    std::error_code ec;
    const fs::path p = fs::weakly_canonical(fs::path(buffer.data()), ec);
    return (ec ? fs::path(buffer.data()) : p).parent_path();
#else
    std::error_code ec;
    const fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path() : p.parent_path();
#endif
}

// Folder of the library or program that holds this code
fs::path ModuleDir() {
#if defined(_WIN32)
    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                              | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&ModuleDir), &self)) return {};
    std::vector<wchar_t> buffer(32768);
    const DWORD n = ::GetModuleFileNameW(self, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (n == 0 || n >= buffer.size()) return {};
    return fs::path(std::wstring(buffer.data(), n)).parent_path();
#else
    Dl_info info;
    if (::dladdr(reinterpret_cast<const void*>(&ModuleDir), &info) == 0 || info.dli_fname == nullptr)
        return {};
    std::error_code ec;
    const fs::path p = fs::weakly_canonical(fs::path(info.dli_fname), ec);
    return (ec ? fs::path(info.dli_fname) : p).parent_path();
#endif
}

}  // namespace

void StrataSetSharedFolder(const G4String& aName, const G4String& aFolder) {
    std::lock_guard<std::mutex> lock(gOverrideMutex);
    if (aFolder.empty()) gOverrides.erase(aName);
    else gOverrides[aName] = aFolder;
}

G4String StrataSharedFolder(const G4String& aName) {
    {
        std::lock_guard<std::mutex> lock(gOverrideMutex);
        const auto it = gOverrides.find(aName);
        if (it != gOverrides.end()) return G4String(it->second);
    }
    std::string var = "STRATA_" + std::string(aName);
    std::transform(var.begin(), var.end(), var.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    std::error_code ec;
    if (const char* env = std::getenv(var.c_str())) {
        if (*env != '\0' && fs::is_directory(fs::path(env), ec)) return G4String(env);
    }
    for (const fs::path& base : {ProgramDir(), ModuleDir()}) {
        if (base.empty()) continue;
        for (const fs::path& p : {base / aName.c_str(),
                                  base / ".." / "Resources" / aName.c_str(),
                                  base / ".." / "share" / "strata" / aName.c_str(),
                                  base / ".." / ".." / "share" / "strata" / aName.c_str()}) {
            if (fs::is_directory(p, ec)) return G4String(fs::weakly_canonical(p, ec).string());
        }
    }
    return "";
}

G4bool StrataResolveDataPath(const G4String& aPath, G4String& aResolved, G4String& aError) {
    const std::string prefix = "ibandl:";
    if (aPath.compare(0, prefix.size(), prefix) != 0) {
        aResolved = aPath;
        return true;
    }
    const G4String folder = StrataSharedFolder("ibandl");
    if (folder.empty()) {
        aError = "the IBANDL tables are not installed with Strata; set STRATA_IBANDL to their folder";
        return false;
    }
    aResolved = G4String((fs::path(folder.c_str()) / aPath.substr(prefix.size())).string());
    return true;
}
