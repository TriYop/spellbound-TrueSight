#include "AdviceExport.h"
#include "AdviceAdapter.h"
#include "audioplugins/common/analysis/AdviceSet.h"
#include "audioplugins/common/analysis/Report.h"
#include <filesystem>
#include <fstream>

namespace analysis = audioplugins::common::analysis;

bool canExportAdvice (const AnalysisResult::Snapshot& snap, const analysis::PresetData* preset)
{
    return preset != nullptr && (snap.peakOverallDbL + snap.peakOverallDbR) / 2.f > -99.f;
}

std::string buildAdviceMarkdown (const AnalysisResult::Snapshot& snap,
                                 const analysis::PresetData& preset, float warmupSec)
{
    if (! canExportAdvice (snap, &preset))
        return {};

    const auto commonSnap = buildAnalysisSnapshot (snap, warmupSec);
    auto advice = analysis::deriveAdvice (commonSnap, preset);
    advice.resonances = buildResonancePeaks (snap);
    return analysis::formatAdviceMarkdown (commonSnap, advice, preset, preset.name);
}

std::string adviceExportFileName (const std::string& presetName)
{
    std::string out = "MixAdvice_";
    for (const char c : presetName)
    {
        switch (c)
        {
            case ' ': out += '_'; break;
            case '(': case ')': case '/': case '\\': case ':': break;
            default:  out += c; break;
        }
    }
    return out + ".md";
}

std::string adviceExportStartDir (const char* home, const char* userProfile)
{
    if (home != nullptr && *home != '\0')
        return std::string (home) + "/Documents";
    if (userProfile != nullptr && *userProfile != '\0')
        return std::string (userProfile) + "/Documents";
    return {};
}

bool writeAdviceExport (const std::string& path, const std::string& markdown)
{
    std::filesystem::path p (path);
    if (! p.has_extension())
        p += ".md";

    std::ofstream out (p, std::ios::binary | std::ios::trunc);
    if (! out)
        return false;
    out << markdown;
    out.flush();
    return static_cast<bool> (out);
}
