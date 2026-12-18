#pragma once
// Everything the advice panel shows about the selected reference preset:
// proximity score (overall and per axis), numeric advice lines and a status.
// Framework-free; the UI only draws it, it computes no score and no text.
#include "AnalysisResult.h"
#include "audioplugins/common/analysis/AdviceText.h"
#include "audioplugins/common/analysis/AnalysisSnapshot.h"
#include "audioplugins/common/analysis/PresetData.h"
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

inline constexpr std::size_t kMaxAdviceLines = 6;
// Integrated audio (integratedSeconds and secondsSinceReset) before the stable score shows.
inline constexpr float kStableScoreSeconds = 30.f;

struct AdvicePanelModel
{
    std::optional<float> score;                        // overall, nullopt if unavailable
    std::array<std::optional<float>, 4> axisScores;    // tonal, stereo, dynamics, loudness
    std::optional<float> stableScore;                  // integrated, after kStableScoreSeconds
    std::vector<std::string> lines;                    // numeric advice, <= kMaxAdviceLines
    std::string status;                                // "No preset" / "Old preset: limited axes" / ""
};

// From one snapshot: score, axes and lines all come from it. No preset: status
// only. A snapshot without signal (overall level non-finite or at the -100 dB
// floor) gives no score and no line.
AdvicePanelModel buildAdvicePanelModel (const audioplugins::common::analysis::AnalysisSnapshot&,
                                        const audioplugins::common::analysis::PresetData*,
                                        audioplugins::common::analysis::Language);

// From the live measurements: score and axes on the 3 s window (tonal, width,
// PLR; loudness and LRA integrated, see buildScoreSnapshot()), lines and
// stableScore on the integrated values; stableScore once both
// integratedSeconds and secondsSinceReset reach kStableScoreSeconds.
// The 3 s band meters only run while there is signal, so during silence the
// live score holds its last value instead of falling.
AdvicePanelModel buildAdvicePanelModel (const AnalysisResult::Snapshot&,
                                        const audioplugins::common::analysis::PresetData*,
                                        audioplugins::common::analysis::Language);

// --- Language ---------------------------------------------------------------

// The "lang" state ("fr"/"en") wins; anything else falls back to the locale.
audioplugins::common::analysis::Language languageFromState (const char* stateValue, const char* localeName);
const char* languageStateValue (audioplugins::common::analysis::Language);
// POSIX precedence for messages: LC_ALL, then LC_MESSAGES, then LANG; empty = unset.
const char* pickLocaleName (const char* lcAll, const char* lcMessages, const char* lang);
// pickLocaleName() on the process environment.
const char* systemLocaleName();

// Fixed UI wording in the chosen language.
struct AdviceLabels
{
    const char* score;
    const char* stable;
    std::array<const char*, 4> axes;   // same order as AdvicePanelModel::axisScores
    const char* rescan;
    const char* reset;
    const char* exportAdvice;
    const char* warmup;
    const char* presetsFolder;
    const char* noAdvice;
};
const AdviceLabels& adviceLabels (audioplugins::common::analysis::Language);
