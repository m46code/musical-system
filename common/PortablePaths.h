#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#elif defined(__linux__) || defined(__APPLE__)
  #include <dlfcn.h>
#endif

namespace SpectralSuite::Portable
{

/**
 * Resolves the directory containing the currently loaded plugin binary (.vst3 / .dll / .so).
 * - Windows (x64 & x86): GetModuleHandleExW + GetModuleFileNameW
 * - Linux (x86_64 & i686): dladdr() via <dlfcn.h>
 * NEVER touches %AppData%, %LocalAppData%, Documents, ~/.config, ~/.local/share, or Registry.
 */
inline std::filesystem::path getModuleBinaryPath()
{
#if defined(_WIN32)
    HMODULE hModule = nullptr;
    const BOOL ok = ::GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&getModuleBinaryPath),
        &hModule);
    if (ok && hModule != nullptr)
    {
        std::wstring buf(32768, L'\0');
        const DWORD len = ::GetModuleFileNameW(hModule, buf.data(), static_cast<DWORD>(buf.size()));
        if (len > 0 && len < buf.size())
        {
            buf.resize(len);
            return std::filesystem::path(buf);
        }
    }
    return std::filesystem::current_path();
#elif defined(__linux__) || defined(__APPLE__)
    Dl_info info {};
    if (::dladdr(reinterpret_cast<const void*>(&getModuleBinaryPath), &info) != 0 && info.dli_fname != nullptr)
    {
        std::filesystem::path p(info.dli_fname);
        std::error_code ec;
        auto canon = std::filesystem::weakly_canonical(p, ec);
        return ec ? p : canon;
    }
    return std::filesystem::current_path();
#else
    return std::filesystem::current_path();
#endif
}

/**
 * Pure helper to map a binary path to its portable parent directory.
 * Handles all standard VST3 bundle layouts on both Windows and Linux:
 *   <install_dir>/SpectralQ4.vst3/Contents/x86_64-win/SpectralQ4.vst3    -> <install_dir>
 *   <install_dir>/SpectralQ4.vst3/Contents/i386-win/SpectralQ4.vst3      -> <install_dir>
 *   <install_dir>/SpectralQ4.vst3/Contents/x86_64-linux/SpectralQ4.so    -> <install_dir>
 *   <install_dir>/SpectralQ4.vst3/Contents/i386-linux/SpectralQ4.so      -> <install_dir>
 *   <install_dir>/SpectralQ4.vst3                                        -> <install_dir>
 */
inline std::filesystem::path resolvePluginBaseDirectoryFromBinary(const std::filesystem::path& binaryPath)
{
    std::filesystem::path p = binaryPath.parent_path();

    const auto archDir = p.filename().string();
    const auto contentsDir = p.parent_path().filename().string();
    if (contentsDir == "Contents" && !p.parent_path().parent_path().empty())
    {
        const auto bundlePath = p.parent_path().parent_path();
        if (bundlePath.extension() == ".vst3")
            return bundlePath.parent_path();
    }
    if (archDir == "Contents" && p.parent_path().extension() == ".vst3")
        return p.parent_path().parent_path();

    return p;
}

/**
 * Returns the portable root directory next to the currently loaded plugin bundle/binary.
 */
inline std::filesystem::path getPluginBaseDirectory()
{
    return resolvePluginBaseDirectoryFromBinary(getModuleBinaryPath());
}

/**
 * Returns <plugin_dir>/<pluginDataFolderName>/ (e.g. SpectralQ4_Data or PitchCraft_Data).
 * Optionally accepts an explicit override root (useful for unit tests).
 */
inline std::filesystem::path getPortableDataDirectory(const std::string& pluginDataFolderName,
                                                      const std::filesystem::path& overrideRoot = {})
{
    std::filesystem::path base = overrideRoot.empty() ? getPluginBaseDirectory() : overrideRoot;
    std::filesystem::path dataDir = base / pluginDataFolderName;
    std::error_code ec;
    std::filesystem::create_directories(dataDir, ec);
    std::filesystem::create_directories(dataDir / "Presets", ec);
    std::filesystem::create_directories(dataDir / "Cache", ec);
    return dataDir;
}

inline std::filesystem::path getSettingsFilePath(const std::string& pluginDataFolderName,
                                                 const std::filesystem::path& overrideRoot = {})
{
    return getPortableDataDirectory(pluginDataFolderName, overrideRoot) / "settings.ini";
}

inline std::filesystem::path getPresetsDirectory(const std::string& pluginDataFolderName,
                                                 const std::filesystem::path& overrideRoot = {})
{
    return getPortableDataDirectory(pluginDataFolderName, overrideRoot) / "Presets";
}

inline std::filesystem::path getCacheDirectory(const std::string& pluginDataFolderName,
                                               const std::filesystem::path& overrideRoot = {})
{
    return getPortableDataDirectory(pluginDataFolderName, overrideRoot) / "Cache";
}

} // namespace SpectralSuite::Portable
