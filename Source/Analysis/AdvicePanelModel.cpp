#include "AdvicePanelModel.h"
#include "AdviceAdapter.h"
#include "audioplugins/common/analysis/ProximityScore.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace an = audioplugins::common::analysis;

namespace
{
std::optional<float> axis (const an::AxisScore& a)
{
    return a.used ? std::optional<float> (a.score) : std::nullopt;
}

bool hasSignal (const an::AnalysisSnapshot& s)
{
    return std::isfinite (s.overallAvgDb) && s.overallAvgDb > -100.f;
}

std::string presetStatus (const an::PresetData* preset, an::Language lang)
{
    const bool fr = lang == an::Language::Fr;
    if (preset == nullptr)
        return fr ? "Aucun preset" : "No preset";
    if (preset->schemaMajor < 2)
        return fr ? "Preset ancien : axes limités" : "Old preset: limited axes";
    if (preset->fromNewerMinor)
        return fr ? "Preset plus récent : champs inconnus ignorés" : "Newer preset: unknown fields ignored";
    return {};
}
}

AdvicePanelModel buildAdvicePanelModel (const an::AnalysisSnapshot& snap, const an::PresetData* preset,
                                        const an::Language lang)
{
    AdvicePanelModel m;
    m.status = presetStatus (preset, lang);
    if (preset == nullptr || ! hasSignal (snap))
        return m;

    const auto p = an::computeProximity (snap, *preset);
    m.score = p.overall;
    m.axisScores = { axis (p.tonal), axis (p.stereo), axis (p.dynamics), axis (p.loudness) };

    for (auto& line : an::deriveTextAdvice (snap, *preset, lang))
    {
        if (m.lines.size() == kMaxAdviceLines)
            break;
        m.lines.push_back (std::move (line.text));
    }
    return m;
}

AdvicePanelModel buildAdvicePanelModel (const AnalysisResult::Snapshot& snap, const an::PresetData* preset,
                                        const an::Language lang)
{
    AdvicePanelModel m = buildAdvicePanelModel (buildScoreSnapshot (snap, ScoreWindow::Integrated), preset, lang);
    // Both windows must hold 30 s: a gap in the song restarts the band averages
    // (signal gate -> resetPeaks()) while integratedSeconds keeps counting.
    if (m.score && std::min (snap.integratedSeconds, snap.secondsSinceReset) >= kStableScoreSeconds)
        m.stableScore = m.score;

    const AdvicePanelModel live = buildAdvicePanelModel (buildScoreSnapshot (snap, ScoreWindow::ShortTerm), preset, lang);
    m.score = live.score;
    m.axisScores = live.axisScores;
    return m;
}

an::Language languageFromState (const char* stateValue, const char* localeName)
{
    if (stateValue != nullptr && std::strcmp (stateValue, "fr") == 0) return an::Language::Fr;
    if (stateValue != nullptr && std::strcmp (stateValue, "en") == 0) return an::Language::En;
    return an::languageFromLocale (localeName);
}

const char* languageStateValue (const an::Language lang)
{
    return lang == an::Language::Fr ? "fr" : "en";
}

const char* pickLocaleName (const char* lcAll, const char* lcMessages, const char* lang)
{
    for (const char* v : { lcAll, lcMessages, lang })
        if (v != nullptr && *v != '\0')
            return v;
    return nullptr;
}

const char* systemLocaleName()
{
    return pickLocaleName (std::getenv ("LC_ALL"), std::getenv ("LC_MESSAGES"), std::getenv ("LANG"));
}

const AdviceLabels& adviceLabels (const an::Language lang)
{
    static const AdviceLabels fr {
        "Score", "stable", { "Tonal", "Stéréo", "Dynamique", "Loudness" },
        "Rescanner", "Remise à zéro", "Exporter",
        "Lancez la lecture pour calculer les recommandations",
        "Dossier des presets : ",
        "Aucun écart notable avec la référence",
    };
    static const AdviceLabels en {
        "Score", "stable", { "Tonal", "Stereo", "Dynamics", "Loudness" },
        "Rescan", "Reset", "Export",
        "Play audio to compute mastering recommendations",
        "Presets folder: ",
        "No notable deviation from the reference",
    };
    return lang == an::Language::Fr ? fr : en;
}
