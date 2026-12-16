#pragma once
// Temp-dir preset library helpers: tests inject these dirs, never the real user ones.
#include "audioplugins/common/analysis/PresetIO.h"
#include "audioplugins/common/analysis/SpellboundPaths.h"
#include <filesystem>
#include <random>
#include <string>

// Distinct per test process, so concurrent runs never share a directory.
inline const std::string& processTag()
{
    static const std::string tag = std::to_string (std::random_device{}());
    return tag;
}

struct TempLibrary
{
    std::filesystem::path root;
    audioplugins::common::analysis::SpellboundDirs dirs;

    explicit TempLibrary (const std::string& id)
        : root (std::filesystem::temp_directory_path() / ("truesight_" + id + "_" + processTag()))
    {
        std::filesystem::remove_all (root);
        dirs.userRoot      = root / "user";
        dirs.systemRoot    = root / "system";
        dirs.legacyPresets = root / "legacy";
    }
    ~TempLibrary() { std::filesystem::remove_all (root); }

    static void write (const std::filesystem::path& dir, const std::string& name,
                       const std::string& description = "test")
    {
        std::filesystem::create_directories (dir);
        audioplugins::common::analysis::PresetData p;
        p.name = name;
        p.description = description;
        audioplugins::common::analysis::PresetIO::save (p, (dir / (name + ".xml")).string());
    }
};
