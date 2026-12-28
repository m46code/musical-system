#pragma once

#include "PortablePaths.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace SpectralSuite::Portable
{

/**
 * Lightweight, zero-dependency INI key-value store strictly backed by
 * <plugin_dir>\<PluginName>_Data\settings.ini and ...\Presets\*.ini.
 * Never touches %AppData%, %LocalAppData%, Documents, or the Windows Registry.
 */
class PortablePresetStore
{
public:
    explicit PortablePresetStore(std::string dataFolderName,
                                 std::filesystem::path overrideRoot = {})
        : folderName_(std::move(dataFolderName)),
          overrideRoot_(std::move(overrideRoot))
    {
    }

    std::filesystem::path dataDir() const
    {
        return getPortableDataDirectory(folderName_, overrideRoot_);
    }

    std::filesystem::path settingsFile() const
    {
        return getSettingsFilePath(folderName_, overrideRoot_);
    }

    std::filesystem::path presetsDir() const
    {
        return getPresetsDirectory(folderName_, overrideRoot_);
    }

    std::filesystem::path cacheDir() const
    {
        return getCacheDirectory(folderName_, overrideRoot_);
    }

    bool saveKeyValues(const std::filesystem::path& filePath,
                       const std::map<std::string, std::string>& kv,
                       const std::string& section = "State") const
    {
        std::error_code ec;
        std::filesystem::create_directories(filePath.parent_path(), ec);
        std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
        if (!out.is_open())
            return false;

        out << "[" << section << "]\n";
        for (const auto& [k, v] : kv)
            out << escape(k) << "=" << escape(v) << "\n";
        out.flush();
        return out.good();
    }

    std::map<std::string, std::string> loadKeyValues(const std::filesystem::path& filePath) const
    {
        std::map<std::string, std::string> kv;
        std::ifstream in(filePath, std::ios::binary);
        if (!in.is_open())
            return kv;

        std::string line;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            line = trim(line);
            if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[')
                continue;

            const auto pos = line.find('=');
            if (pos == std::string::npos)
                continue;

            kv[unescape(trim(line.substr(0, pos)))] = unescape(line.substr(pos + 1));
        }
        return kv;
    }

    bool saveSettings(const std::map<std::string, std::string>& kv) const
    {
        return saveKeyValues(settingsFile(), kv, "Settings");
    }

    std::map<std::string, std::string> loadSettings() const
    {
        return loadKeyValues(settingsFile());
    }

    bool savePreset(const std::string& presetName,
                    const std::map<std::string, std::string>& kv) const
    {
        const auto safeName = sanitizeFilename(presetName);
        if (safeName.empty())
            return false;
        return saveKeyValues(presetsDir() / (safeName + ".ini"), kv, "Preset");
    }

    std::map<std::string, std::string> loadPreset(const std::string& presetName) const
    {
        const auto safeName = sanitizeFilename(presetName);
        if (safeName.empty())
            return {};
        return loadKeyValues(presetsDir() / (safeName + ".ini"));
    }

    std::vector<std::string> listPresets() const
    {
        std::vector<std::string> names;
        std::error_code ec;
        const auto dir = presetsDir();
        if (!std::filesystem::exists(dir, ec))
            return names;

        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".ini")
                names.push_back(entry.path().stem().string());
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    static std::string sanitizeFilename(const std::string& raw)
    {
        std::string out;
        out.reserve(raw.size());
        for (unsigned char ch : raw)
        {
            if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
                ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
                out.push_back('_');
            else if (ch >= 32)
                out.push_back(static_cast<char>(ch));
        }
        return trim(out);
    }

private:
    std::string folderName_;
    std::filesystem::path overrideRoot_;

    static std::string trim(const std::string& s)
    {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
            ++start;
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
            --end;
        return s.substr(start, end - start);
    }

    static std::string escape(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (char c : s)
        {
            if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else out.push_back(c);
        }
        return out;
    }

    static std::string unescape(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '\\' && i + 1 < s.size())
            {
                const char n = s[i + 1];
                if (n == 'n') { out.push_back('\n'); ++i; }
                else if (n == 'r') { out.push_back('\r'); ++i; }
                else if (n == '\\') { out.push_back('\\'); ++i; }
                else out.push_back(s[i]);
            }
            else
            {
                out.push_back(s[i]);
            }
        }
        return out;
    }
};

} // namespace SpectralSuite::Portable
