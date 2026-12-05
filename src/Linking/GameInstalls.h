#pragma once

// MW3 x64 fork: finds installed copies of MW3 and MW2, so .ff files do not have to be copied next to the Linker.
// No disk-wide search: only the usual game folders of every drive and the Steam libraries.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace game_installs
{
    namespace fs = std::filesystem;

    struct Installs
    {
        std::vector<fs::path> mw3;
        std::vector<fs::path> mw2;
    };

    inline std::string Env(const char* name)
    {
#ifdef _MSC_VER
        char* value = nullptr;
        size_t length = 0;
        if (_dupenv_s(&value, &length, name) != 0 || !value)
            return {};
        std::string result(value);
        std::free(value);
        return result;
#else
        const auto* value = std::getenv(name);
        return value ? value : "";
#endif
    }

    inline void AddInstall(Installs& installs, const fs::path& folder)
    {
        std::error_code ec;
        if (!fs::is_directory(folder / "zone", ec))
            return;
        if (fs::exists(folder / "iw5sp.exe", ec) || fs::exists(folder / "iw5mp.exe", ec))
            installs.mw3.emplace_back(folder);
        else if (fs::exists(folder / "iw4sp.exe", ec) || fs::exists(folder / "iw4mp.exe", ec))
            installs.mw2.emplace_back(folder);
    }

    inline void AddChildren(Installs& installs, const fs::path& parent)
    {
        std::error_code ec;
        for (fs::directory_iterator it(parent, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            AddInstall(installs, it->path());
    }

    // OAT_MW3_PATH / OAT_MW2_PATH override the search
    inline Installs Find()
    {
        Installs installs;
        for (const auto* variable : {"OAT_MW3_PATH", "OAT_MW2_PATH"})
        {
            const auto value = Env(variable);
            if (!value.empty())
                AddInstall(installs, value);
        }

        std::vector<fs::path> libraries;
        for (const auto* variable : {"ProgramFiles(x86)", "ProgramFiles"})
        {
            const auto programFiles = Env(variable);
            if (programFiles.empty())
                continue;
            libraries.emplace_back(fs::path(programFiles) / "Steam");
            libraries.emplace_back(fs::path(programFiles) / "Activision");

            // other Steam libraries are listed as: "path"  "D:\\SteamLibrary"
            std::ifstream vdf(fs::path(programFiles) / "Steam" / "steamapps" / "libraryfolders.vdf");
            std::string line;
            while (std::getline(vdf, line))
            {
                const auto key = line.find("\"path\"");
                if (key == std::string::npos)
                    continue;
                const auto start = line.find('"', key + 6);
                const auto end = line.rfind('"');
                if (start == std::string::npos || end <= start)
                    continue;
                std::string path;
                for (auto i = start + 1; i < end; i++)
                {
                    path += line[i];
                    if (line[i] == '\\' && i + 1 < end && line[i + 1] == '\\')
                        i++;
                }
                libraries.emplace_back(path);
            }
        }

        for (auto drive = 'C'; drive <= 'Z'; drive++)
        {
            const fs::path root(std::string(1, drive) + ":/");
            std::error_code ec;
            if (!fs::is_directory(root, ec))
                continue;
            for (const auto* folder : {"Games", "Jogos"})
                AddChildren(installs, root / folder);
            libraries.emplace_back(root / "SteamLibrary");
        }

        for (const auto& library : libraries)
        {
            AddChildren(installs, library / "steamapps" / "common");
            AddChildren(installs, library);
        }

        return installs;
    }

    // <install>/zone/x.ff or <install>/zone/<language>/x.ff
    inline fs::path FindZone(const std::vector<fs::path>& installs, const std::string& fileName)
    {
        for (const auto& install : installs)
        {
            std::error_code ec;
            const auto zone = install / "zone";
            if (fs::is_regular_file(zone / fileName, ec))
                return zone / fileName;
            for (fs::directory_iterator it(zone, ec), end; !ec && it != end; it.increment(ec))
            {
                if (fs::is_regular_file(it->path() / fileName, ec))
                    return it->path() / fileName;
            }
        }
        return {};
    }
} // namespace game_installs
