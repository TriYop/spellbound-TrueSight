// TrueSight/Tests/test_advice_export.cpp
#include "../Source/Analysis/AdviceExport.h"
#include "test_runner.h"
#include <filesystem>
#include <fstream>
#include <sstream>

using audioplugins::common::analysis::PresetData;
namespace fs = std::filesystem;

static AnalysisResult::Snapshot measuredSnapshot()
{
    AnalysisResult::Snapshot snap{};
    snap.integratedLufs = -14.f;
    snap.shortTermLufs  = -12.5f;
    snap.truePeakDbtp   = -1.f;
    snap.plrDb          = 13.f;
    snap.lraLu          = 7.f;
    for (int i = 0; i < AnalysisResult::numBands; ++i)
    {
        const auto b = static_cast<size_t>(i);
        snap.avgRmsDbL[b] = -20.f - static_cast<float>(i);
        snap.avgRmsDbR[b] = -22.f - static_cast<float>(i);
    }
    snap.peakOverallDbL = -6.f;
    snap.peakOverallDbR = -8.f;
    return snap;
}

static PresetData testPreset()
{
    PresetData p;
    p.name = "Rock/Pop (Loud)";
    p.description = "test preset";
    return p;
}

static std::string readFile(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss; ss << in.rdbuf();
    return ss.str();
}

static void canExport_requires_signal_and_preset()
{
    const PresetData preset = testPreset();
    CHECK(canExportAdvice(measuredSnapshot(), &preset));
    CHECK(! canExportAdvice(measuredSnapshot(), nullptr));
    CHECK(! canExportAdvice(AnalysisResult::Snapshot{}, &preset));   // peaks at -100
    auto weak = measuredSnapshot();
    weak.peakOverallDbL = -99.f; weak.peakOverallDbR = -99.f;        // avg == -99, not > -99
    CHECK(! canExportAdvice(weak, &preset));
}

static void markdown_contains_preset_name_and_band_table()
{
    const std::string md = buildAdviceMarkdown(measuredSnapshot(), testPreset(), 8.f);
    CHECK(md.find("# Mix Advice Export") != std::string::npos);
    CHECK(md.find("Rock/Pop (Loud)") != std::string::npos);
    CHECK(md.find("## 7-Band EQ") != std::string::npos);
    CHECK(md.find("## Analysis -- Measured Values") != std::string::npos);
}

static void markdown_lists_live_resonances()
{
    auto snap = measuredSnapshot();
    snap.resonanceCount = 1;
    snap.resonanceFreqHz[0] = 1234.f;
    snap.resonanceQ[0] = 4.f;
    snap.resonanceGainDb[0] = -3.f;
    const std::string md = buildAdviceMarkdown(snap, testPreset(), 8.f);
    CHECK(md.find("1234") != std::string::npos);
    CHECK(md.find("_No resonances detected._") == std::string::npos);
}

static void markdown_empty_without_signal()
{
    CHECK(buildAdviceMarkdown(AnalysisResult::Snapshot{}, testPreset(), 8.f).empty());
}

static void filename_sanitises()
{
    CHECK(adviceExportFileName("Rock/Pop (Loud)") == "MixAdvice_RockPop_Loud.md");
    CHECK(adviceExportFileName("a\\b:c") == "MixAdvice_abc.md");
    const std::string u = adviceExportFileName("\xC3\x89lectro");   // "Électro"
    CHECK(u == "MixAdvice_\xC3\x89lectro.md");
    CHECK(u.find('/') == std::string::npos && u.find('\\') == std::string::npos);
}

static void startdir_prefers_home_then_userprofile_then_empty()
{
    CHECK(adviceExportStartDir("/home/u", "C:\\Users\\u") == "/home/u/Documents");
    CHECK(adviceExportStartDir("", "C:\\Users\\u") == "C:\\Users\\u/Documents");
    CHECK(adviceExportStartDir(nullptr, "/up") == "/up/Documents");
    CHECK(adviceExportStartDir("", "").empty());
    CHECK(adviceExportStartDir(nullptr, nullptr).empty());
}

static fs::path tempDir()
{
    const fs::path d = fs::temp_directory_path() / "truesight_advice_export_test";
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

static void write_appends_md_when_no_extension()
{
    const fs::path d = tempDir();
    CHECK(writeAdviceExport((d / "out").string(), "hello"));
    CHECK(fs::exists(d / "out.md"));
    CHECK(! fs::exists(d / "out"));
    CHECK(readFile(d / "out.md") == "hello");
    fs::remove_all(d);
}

static void write_keeps_existing_extension()
{
    const fs::path d = tempDir();
    CHECK(writeAdviceExport((d / "out.txt").string(), "hi"));
    CHECK(fs::exists(d / "out.txt"));
    CHECK(! fs::exists(d / "out.txt.md"));
    fs::remove_all(d);
}

static void write_fails_for_missing_directory()
{
    const fs::path d = tempDir();
    CHECK(! writeAdviceExport((d / "nope" / "out.md").string(), "x"));
    fs::remove_all(d);
}

int main()
{
    canExport_requires_signal_and_preset();
    markdown_contains_preset_name_and_band_table();
    markdown_lists_live_resonances();
    markdown_empty_without_signal();
    filename_sanitises();
    startdir_prefers_home_then_userprofile_then_empty();
    write_appends_md_when_no_extension();
    write_keeps_existing_extension();
    write_fails_for_missing_directory();
    TEST_SUMMARY();
    return 0;
}
