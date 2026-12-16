#pragma once

#include <cstdlib>
#include <filesystem>

namespace app {
inline std::filesystem::path LauncherData() {
#ifdef _WIN32
    const auto* path = _wgetenv(L"RECOMPLAUNCHER_DATA");
#else
    const auto* path = std::getenv("RECOMPLAUNCHER_DATA");
#endif
    if (path && *path && std::filesystem::path(path).is_absolute()) return path;
    return {};
}
}  // namespace app
