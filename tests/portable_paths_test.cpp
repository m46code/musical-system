#include "PortablePresetStore.h"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>

using namespace SpectralSuite::Portable;

int main()
{
    const auto tmpRoot = std::filesystem::temp_directory_path() / "spectral_suite_portable_test";
    std::error_code ec;
    std::filesystem::remove_all(tmpRoot, ec);

    PortablePresetStore sq4Store("SpectralQ4_Data", tmpRoot);
    PortablePresetStore pcStore("PitchCraft_Data", tmpRoot);

    // 1. Verify folders are created strictly beneath tmpRoot (no AppData / Documents / ~/.config)
    assert(sq4Store.dataDir() == tmpRoot / "SpectralQ4_Data");
    assert(pcStore.dataDir() == tmpRoot / "PitchCraft_Data");
    assert(std::filesystem::exists(sq4Store.presetsDir()));
    assert(std::filesystem::exists(pcStore.presetsDir()));
    assert(std::filesystem::exists(sq4Store.cacheDir()));

    // 2. Settings round-trip
    std::map<std::string, std::string> cfg {
        { "outGainDb", "1.500000" },
        { "analyzerFreeze", "1" }
    };
    assert(sq4Store.saveSettings(cfg));
    const auto loadedCfg = sq4Store.loadSettings();
    assert(loadedCfg.at("outGainDb") == "1.500000");
    assert(loadedCfg.at("analyzerFreeze") == "1");

    // 3. Preset sanitization & round-trip
    assert(pcStore.savePreset("Vocal:Lead/Test?", { { "scale", "2" }, { "refA4Hz", "432.0" } }));
    const auto presets = pcStore.listPresets();
    assert(presets.size() == 1);
    const auto loadedPreset = pcStore.loadPreset("Vocal:Lead/Test?");
    assert(loadedPreset.at("scale") == "2");
    assert(loadedPreset.at("refA4Hz") == "432.0");

    // 4. Verify module path resolver returns a non-empty valid path
    const auto modPath = getModuleBinaryPath();
    assert(!modPath.empty());

    // 5. Verify bundle layout stripping for all 4 target architectures
    assert(resolvePluginBaseDirectoryFromBinary(
               std::filesystem::path("/usb/VST3/SpectralQ4.vst3/Contents/x86_64-win/SpectralQ4.vst3"))
           == std::filesystem::path("/usb/VST3"));
    assert(resolvePluginBaseDirectoryFromBinary(
               std::filesystem::path("/usb/VST3/SpectralQ4.vst3/Contents/i386-win/SpectralQ4.vst3"))
           == std::filesystem::path("/usb/VST3"));
    assert(resolvePluginBaseDirectoryFromBinary(
               std::filesystem::path("/home/user/PortableVST/PitchCraft.vst3/Contents/x86_64-linux/PitchCraft.so"))
           == std::filesystem::path("/home/user/PortableVST"));
    assert(resolvePluginBaseDirectoryFromBinary(
               std::filesystem::path("/home/user/PortableVST/PitchCraft.vst3/Contents/i386-linux/PitchCraft.so"))
           == std::filesystem::path("/home/user/PortableVST"));

    std::filesystem::remove_all(tmpRoot, ec);
    std::cout << "[PASS] portable_paths_test: all 5 checks passed.\n";
    return 0;
}
