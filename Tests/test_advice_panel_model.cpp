// AdvicePanelModel: everything the advice panel shows (score, axes, numeric
// advice, status), computed outside the UI.
#include "Analysis/AdvicePanelModel.h"
#include "audioplugins/common/analysis/AdviceText.h"
#include "test_runner.h"
#include <cmath>
#include <limits>
#include <string>

using namespace audioplugins::common::analysis;

namespace {
constexpr size_t kTonal = 0, kStereo = 1, kDynamics = 2, kLoudness = 3;

PresetData v2Preset()
{
    PresetData p;
    p.name = "Ref";
    for (size_t i = 0; i < p.bandRmsDb.size(); ++i)
    {
        p.bandRmsDb[i] = -20.f - static_cast<float>(i);
        p.bandWidthDb[i] = -8.f;
    }
    p.overallRmsDb = -14.f;
    p.integratedLufs = -10.f;
    p.plrDb = 9.f;
    p.lraLu = 6.f;
    p.truePeakDbtp = -1.f;
    return p;
}

PresetData v1Preset()
{
    PresetData p;
    p.name = "Old";
    for (size_t i = 0; i < p.bandRmsDb.size(); ++i)
        p.bandRmsDb[i] = -20.f - static_cast<float>(i);
    p.overallRmsDb = -14.f;
    p.schemaMajor = 1;
    p.schemaMinor = 0;
    return p;
}

// A mix measured exactly like the preset.
AnalysisSnapshot snapshotFrom(const PresetData& p)
{
    AnalysisSnapshot s;
    for (size_t i = 0; i < s.bands.size(); ++i)
    {
        s.bands[i].avgRmsDb = p.bandRmsDb[i];
        s.bands[i].widthDb = p.bandWidthDb[i].value_or(-8.f);
    }
    s.overallAvgDb = p.overallRmsDb;
    s.integratedLufs = p.integratedLufs.value_or(-10.f);
    s.shortTermLufs = s.integratedLufs;
    s.plrDb = p.plrDb.value_or(9.f);
    s.truePeakDbtp = p.truePeakDbtp.value_or(-1.f);
    s.lraLu = p.lraLu.value_or(6.f);
    return s;
}

bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }
bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
}

static void model_without_preset_says_none_and_has_no_score()
{
    const auto snap = snapshotFrom(v2Preset());
    const auto fr = buildAdvicePanelModel(snap, nullptr, Language::Fr);
    CHECK(! fr.score);
    CHECK(! fr.stableScore);
    for (const auto& a : fr.axisScores) CHECK(! a);
    CHECK(fr.lines.empty());
    CHECK(fr.status == "Aucun preset");
    CHECK(buildAdvicePanelModel(snap, nullptr, Language::En).status == "No preset");
}

static void model_with_v1_preset_marks_limited_axes()
{
    const PresetData p = v1Preset();
    auto snap = snapshotFrom(v2Preset());   // the mix has every measurement
    snap.bands[2].avgRmsDb += 5.f;
    const auto fr = buildAdvicePanelModel(snap, &p, Language::Fr);
    CHECK(fr.score.has_value());
    CHECK(fr.axisScores[kTonal].has_value());
    CHECK(! fr.axisScores[kStereo]);
    CHECK(! fr.axisScores[kDynamics]);
    CHECK(! fr.axisScores[kLoudness]);
    CHECK_MSG(fr.score && fr.axisScores[kTonal] && *fr.score == *fr.axisScores[kTonal],
              "the overall score only averages the available axis");
    CHECK(fr.status == "Preset ancien : axes limités");
    CHECK(buildAdvicePanelModel(snap, &p, Language::En).status == "Old preset: limited axes");
    // Only tonal advice: the old preset has no loudness/width/PLR reference.
    CHECK(fr.lines.size() == 1);
    CHECK(! fr.lines.empty() && contains(fr.lines[0], "La bande"));
}

static void model_with_v2_preset_has_all_axes_and_lines_in_chosen_language()
{
    const PresetData p = v2Preset();
    auto snap = snapshotFrom(p);
    snap.bands[1].avgRmsDb += 4.f;     // tonal
    snap.bands[3].widthDb = 0.f;       // +8 dB wider
    snap.integratedLufs = -7.f;        // +3 LU
    snap.plrDb = 5.f;                  // -4 dB, squashed

    const auto fr = buildAdvicePanelModel(snap, &p, Language::Fr);
    for (const auto& a : fr.axisScores) CHECK(a.has_value());
    CHECK(fr.score && *fr.score > 0.f && *fr.score < 100.f);
    CHECK(fr.status.empty());
    CHECK(fr.lines.size() == 4);
    CHECK(! fr.lines.empty() && contains(fr.lines[0], "plus large"));   // largest first
    bool frLoudness = false;
    for (const auto& l : fr.lines) frLoudness = frLoudness || contains(l, "Loudness intégré 3,0 LU au-dessus");
    CHECK(frLoudness);

    const auto en = buildAdvicePanelModel(snap, &p, Language::En);
    CHECK(en.lines.size() == 4);
    CHECK(! en.lines.empty() && contains(en.lines[0], "wider"));
    bool enLoudness = false;
    for (const auto& l : en.lines) enLoudness = enLoudness || contains(l, "Integrated loudness is 3.0 LU above");
    CHECK(enLoudness);
    CHECK(en.score && fr.score && *en.score == *fr.score);
}

static void lines_capped_at_six()
{
    const PresetData p = v2Preset();
    auto snap = snapshotFrom(p);
    for (size_t i = 0; i < snap.bands.size(); ++i)
    {
        snap.bands[i].avgRmsDb += (i % 2 == 0 ? 1.f : -1.f) * (3.f + static_cast<float>(i));
        snap.bands[i].widthDb = -8.f + 4.f + static_cast<float>(i);
    }
    snap.integratedLufs = -2.f;
    snap.plrDb = 2.f;
    const auto all = deriveTextAdvice(snap, p, Language::En);
    CHECK(all.size() > 6);
    const auto m = buildAdvicePanelModel(snap, &p, Language::En);
    CHECK(m.lines.size() == kMaxAdviceLines);
    CHECK(kMaxAdviceLines == 6);
    for (size_t i = 0; i < m.lines.size() && i < all.size(); ++i)
        CHECK_MSG(m.lines[i] == all[i].text, "the six largest deviations, in order");
}

static void identical_to_preset_gives_score_100()
{
    const PresetData p = v2Preset();
    const auto m = buildAdvicePanelModel(snapshotFrom(p), &p, Language::En);
    CHECK(m.score && near(*m.score, 100.f, 1e-3f));
    for (const auto& a : m.axisScores) CHECK(a && near(*a, 100.f, 1e-3f));
    CHECK(m.lines.empty());
    CHECK(m.status.empty());
}

static void nan_snapshot_gives_no_score()
{
    const PresetData p = v2Preset();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    AnalysisSnapshot s;
    for (auto& b : s.bands) { b.avgRmsDb = nan; b.widthDb = nan; }
    s.overallAvgDb = nan;
    s.integratedLufs = nan;
    s.plrDb = nan;
    s.lraLu = nan;
    const auto m = buildAdvicePanelModel(s, &p, Language::En);
    CHECK(! m.score);
    for (const auto& a : m.axisScores) CHECK(! a);
    CHECK(m.lines.empty());
}

static void silent_snapshot_gives_no_score()
{
    const PresetData p = v2Preset();
    const auto m = buildAdvicePanelModel(AnalysisSnapshot{}, &p, Language::En);   // -100 dB floors
    CHECK(! m.score);
    CHECK(m.lines.empty());
    CHECK(m.status.empty());
}

static void newer_minor_preset_is_flagged()
{
    PresetData p = v2Preset();
    p.schemaMinor = 3;
    p.fromNewerMinor = true;
    CHECK(buildAdvicePanelModel(snapshotFrom(p), &p, Language::Fr).status
          == "Preset plus récent : champs inconnus ignorés");
    CHECK(buildAdvicePanelModel(snapshotFrom(p), &p, Language::En).status
          == "Newer preset: unknown fields ignored");
}

// --- From the live measurements ----------------------------------------------

static AnalysisResult::Snapshot measuredLike(const PresetData& p)
{
    AnalysisResult::Snapshot r{};
    for (size_t i = 0; i < r.avgRmsDbL.size(); ++i)
    {
        r.avgRmsDbL[i] = r.avgRmsDbR[i] = p.bandRmsDb[i];
        r.shortRmsDbL[i] = r.shortRmsDbR[i] = p.bandRmsDb[i];
        r.widthDb[i] = r.shortWidthDb[i] = *p.bandWidthDb[i];
    }
    r.avgOverallRmsDbL = r.avgOverallRmsDbR = p.overallRmsDb;
    r.shortOverallRmsDbL = r.shortOverallRmsDbR = p.overallRmsDb;
    r.overallRmsDbL = r.overallRmsDbR = p.overallRmsDb;
    r.peakOverallDbL = r.peakOverallDbR = p.overallRmsDb + 3.f;
    r.integratedLufs = *p.integratedLufs;
    r.shortTermLufs = *p.integratedLufs;
    r.plrDb = r.shortPlrDb = *p.plrDb;
    r.truePeakDbtp = *p.truePeakDbtp;
    r.lraLu = *p.lraLu;
    r.integratedSeconds = 5.f;
    r.secondsSinceReset = 5.f;
    return r;
}

static void stable_score_waits_for_30s_of_integrated_audio()
{
    const PresetData p = v2Preset();
    auto r = measuredLike(p);
    r.integratedSeconds = 29.9f;
    r.secondsSinceReset = 100.f;
    CHECK(! buildAdvicePanelModel(r, &p, Language::En).stableScore);
    r.integratedSeconds = 30.f;
    r.secondsSinceReset = 30.f;
    const auto m = buildAdvicePanelModel(r, &p, Language::En);
    CHECK(m.stableScore && near(*m.stableScore, 100.f, 1e-3f));
    CHECK(m.score && near(*m.score, 100.f, 1e-3f));
}

// A gap in the song restarts the band averages (signal gate -> resetPeaks()) while
// integratedSeconds keeps counting: the stable score waits for 30 s of band data too.
static void gap_restarts_band_averages()
{
    const PresetData p = v2Preset();
    auto r = measuredLike(p);
    r.integratedSeconds = 120.f;
    r.secondsSinceReset = 5.f;
    const auto m = buildAdvicePanelModel(r, &p, Language::En);
    CHECK(! m.stableScore);
    CHECK_MSG(m.score.has_value(), "the live score does not wait");
}

static void live_score_follows_short_term_and_advice_the_integrated_levels()
{
    const PresetData p = v2Preset();
    auto r = measuredLike(p);
    r.integratedSeconds = 60.f;
    r.secondsSinceReset = 60.f;
    r.shortRmsDbL[2] += 6.f; r.shortRmsDbR[2] += 6.f;   // the last 3 s drifted
    const auto m = buildAdvicePanelModel(r, &p, Language::En);
    CHECK(m.score && *m.score < 100.f);
    CHECK(m.stableScore && near(*m.stableScore, 100.f, 1e-3f));
    CHECK_MSG(m.lines.empty(), "advice lines come from the integrated levels, not the 3 s window");

    r.avgRmsDbL[2] += 6.f; r.avgRmsDbR[2] += 6.f;
    const auto m2 = buildAdvicePanelModel(r, &p, Language::En);
    CHECK(m2.lines.size() == 1);
}

static void live_score_uses_short_term_width_and_plr()
{
    const PresetData p = v2Preset();
    auto r = measuredLike(p);
    r.integratedSeconds = r.secondsSinceReset = 60.f;
    r.shortWidthDb.fill(4.f);    // the last 3 s are much wider
    r.shortPlrDb = 3.f;          // and more squashed
    const auto m = buildAdvicePanelModel(r, &p, Language::En);
    CHECK(m.axisScores[1] && *m.axisScores[1] < 50.f);
    CHECK(m.axisScores[2] && *m.axisScores[2] < 50.f);
    CHECK(m.stableScore && near(*m.stableScore, 100.f, 1e-3f));
    CHECK_MSG(m.lines.empty(), "advice stays on the integrated values");
}

static void measured_overload_without_preset_or_signal()
{
    const PresetData p = v2Preset();
    const auto none = buildAdvicePanelModel(measuredLike(p), nullptr, Language::En);
    CHECK(! none.score && ! none.stableScore && none.status == "No preset");
    const auto silent = buildAdvicePanelModel(AnalysisResult::Snapshot{}, &p, Language::En);
    CHECK(! silent.score && ! silent.stableScore && silent.lines.empty());
}

// --- Language ----------------------------------------------------------------

static void language_state_wins_over_locale()
{
    CHECK(languageFromState("fr", "en_US.UTF-8") == Language::Fr);
    CHECK(languageFromState("en", "fr_FR.UTF-8") == Language::En);
    CHECK(languageFromState("", "fr_FR.UTF-8") == Language::Fr);
    CHECK(languageFromState(nullptr, "fr") == Language::Fr);
    CHECK(languageFromState("junk", "fr_CA") == Language::Fr);
    CHECK(languageFromState(nullptr, nullptr) == Language::En);
    CHECK(std::string(languageStateValue(Language::Fr)) == "fr");
    CHECK(std::string(languageStateValue(Language::En)) == "en");
}

static void locale_follows_posix_precedence()
{
    CHECK(std::string(pickLocaleName("fr_FR", "en_US", "en_GB")) == "fr_FR");
    CHECK(std::string(pickLocaleName("", "fr_FR", "en_GB")) == "fr_FR");
    CHECK(std::string(pickLocaleName(nullptr, nullptr, "fr_BE")) == "fr_BE");
    CHECK(pickLocaleName(nullptr, "", nullptr) == nullptr);
}

static void labels_are_translated()
{
    const auto& fr = adviceLabels(Language::Fr);
    const auto& en = adviceLabels(Language::En);
    CHECK(std::string(fr.rescan) == "Rescanner");
    CHECK(std::string(fr.reset) == "Remise à zéro");
    CHECK(std::string(en.rescan) == "Rescan");
    CHECK(std::string(en.reset) == "Reset");
    CHECK(std::string(fr.axes[kStereo]) == "Stéréo");
    CHECK(std::string(en.axes[kDynamics]) == "Dynamics");
}

static void adviceLabels_have_export_in_both_languages()
{
    CHECK(std::string(adviceLabels(Language::En).exportAdvice) == "Export");
    CHECK(std::string(adviceLabels(Language::Fr).exportAdvice) == "Exporter");
}

int main()
{
    model_without_preset_says_none_and_has_no_score();
    model_with_v1_preset_marks_limited_axes();
    model_with_v2_preset_has_all_axes_and_lines_in_chosen_language();
    lines_capped_at_six();
    identical_to_preset_gives_score_100();
    nan_snapshot_gives_no_score();
    silent_snapshot_gives_no_score();
    newer_minor_preset_is_flagged();
    stable_score_waits_for_30s_of_integrated_audio();
    gap_restarts_band_averages();
    live_score_uses_short_term_width_and_plr();
    live_score_follows_short_term_and_advice_the_integrated_levels();
    measured_overload_without_preset_or_signal();
    language_state_wins_over_locale();
    locale_follows_posix_precedence();
    labels_are_translated();
    adviceLabels_have_export_in_both_languages();
    TEST_SUMMARY();
}
