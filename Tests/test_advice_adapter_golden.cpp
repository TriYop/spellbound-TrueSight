// TrueSight/Tests/test_advice_adapter_golden.cpp
//
// Golden-vector values captured from a standalone program mirroring the
// exact pre-migration inline formulas in PluginEditor.cpp's drawAdvicePanel
// (see task-7-report.md for the capture command + raw output):
//   warmup eqGain=-1.000000
//   steady eqGain=-1.000000
//   limiterTarget notReady=-15.000000
//   limiterTarget ready=-14.100000
#include "../Source/Analysis/AdviceAdapter.h"
#include "audioplugins/common/analysis/AdviceSet.h"
#include "test_runner.h"
#include <cmath>


using audioplugins::common::analysis::AnalysisSnapshot;

static AnalysisResult::Snapshot measuredSnapshot()
{
    AnalysisResult::Snapshot snap{};
    snap.integratedLufs = -14.f;
    snap.shortTermLufs  = -12.5f;
    snap.truePeakDbtp   = -1.f;
    snap.plrDb          = 13.f;
    snap.lraLu          = 7.f;
    snap.shortPlrDb     = 6.f;
    for (int i = 0; i < AnalysisResult::numBands; ++i)
    {
        const auto b = static_cast<size_t>(i);
        snap.widthDb[b]   = -10.f + static_cast<float>(i);
        snap.avgRmsDbL[b] = -20.f - static_cast<float>(i); snap.avgRmsDbR[b] = -22.f - static_cast<float>(i);
        snap.shortRmsDbL[b] = -30.f; snap.shortRmsDbR[b] = -32.f;
        snap.shortWidthDb[b] = -20.f + static_cast<float>(i);
    }
    snap.overallRmsDbL = -50.f;      snap.overallRmsDbR = -50.f;       // 100 ms
    snap.shortOverallRmsDbL = -16.f; snap.shortOverallRmsDbR = -18.f;  // 3 s
    snap.avgOverallRmsDbL = -11.f;   snap.avgOverallRmsDbR = -13.f;    // since resetPeaks
    return snap;
}

static void snapshot_contains_new_fields()
{
    const AnalysisSnapshot s = buildAnalysisSnapshot(measuredSnapshot(), 8.f);
    CHECK(s.integratedLufs && *s.integratedLufs == -14.f);
    CHECK(s.shortTermLufs && *s.shortTermLufs == -12.5f);
    CHECK(s.truePeakDbtp && *s.truePeakDbtp == -1.f);
    CHECK(s.plrDb && *s.plrDb == 13.f);
    for (int i = 0; i < AnalysisResult::numBands; ++i)
        CHECK(s.bands[static_cast<size_t>(i)].widthDb
              && *s.bands[static_cast<size_t>(i)].widthDb == -10.f + static_cast<float>(i));
    CHECK_MSG(s.lraLu == 7.f, "deriveAdvice keeps the measured LRA");
}

// Floor/absent markers must become nullopt: Common scores the floors as real readings.
static void silent_snapshot_leaves_new_fields_absent()
{
    const AnalysisSnapshot s = buildAnalysisSnapshot(AnalysisResult::Snapshot{}, 8.f);
    CHECK(! s.integratedLufs);
    CHECK(! s.shortTermLufs);
    CHECK(! s.truePeakDbtp);
    CHECK(! s.plrDb);
    for (const auto& band : s.bands) CHECK(! band.widthDb);
    CHECK_MSG(s.lraLu == 12.f, "deriveAdvice keeps its neutral LRA before it is ready");

    AnalysisResult::Snapshot nan{};
    nan.integratedLufs = std::nanf("");
    nan.plrDb = std::nanf("");
    nan.widthDb[2] = std::nanf("");
    const AnalysisSnapshot n = buildAnalysisSnapshot(nan, 8.f);
    CHECK(! n.integratedLufs);
    CHECK(! n.plrDb);
    CHECK(! n.bands[2].widthDb);
}

static void score_snapshot_short_term_uses_3s_levels()
{
    const AnalysisSnapshot s = buildScoreSnapshot(measuredSnapshot(), ScoreWindow::ShortTerm);
    for (const auto& band : s.bands) CHECK(band.avgRmsDb == -31.f);
    CHECK(s.overallAvgDb == -17.f);
    CHECK(s.integratedLufs && *s.integratedLufs == -14.f);   // loudness axis: integrated
    CHECK_MSG(s.plrDb && *s.plrDb == 6.f, "short-term PLR");
    CHECK_MSG(s.bands[0].widthDb && *s.bands[0].widthDb == -20.f, "3 s width");
    CHECK(s.bands[6].widthDb && *s.bands[6].widthDb == -14.f);
    CHECK_MSG(s.lraLu == 7.f, "LRA stays integrated");

    AnalysisResult::Snapshot silent = measuredSnapshot();
    silent.shortPlrDb = AnalysisResult::kAbsent;
    silent.shortWidthDb[2] = AnalysisResult::kAbsent;
    const AnalysisSnapshot a = buildScoreSnapshot(silent, ScoreWindow::ShortTerm);
    CHECK(! a.plrDb);
    CHECK(! a.bands[2].widthDb);
}

static void score_snapshot_integrated_uses_average_levels()
{
    const AnalysisSnapshot s = buildScoreSnapshot(measuredSnapshot(), ScoreWindow::Integrated);
    CHECK(s.bands[0].avgRmsDb == -21.f);
    CHECK(s.bands[3].avgRmsDb == -24.f);
    CHECK(s.overallAvgDb == -12.f);
    CHECK(s.integratedLufs && *s.integratedLufs == -14.f);
    CHECK_MSG(s.plrDb && *s.plrDb == 13.f, "integrated PLR");
    CHECK_MSG(s.bands[0].widthDb && *s.bands[0].widthDb == -10.f, "integrated width");
}

// The neutral 12 LU only suits deriveAdvice: the score must ignore an unready LRA.
static void score_snapshot_lra_absent_until_ready()
{
    AnalysisResult::Snapshot snap = measuredSnapshot();
    snap.lraLu = 0.f;
    CHECK(std::isnan(buildScoreSnapshot(snap, ScoreWindow::ShortTerm).lraLu));
    CHECK(std::isnan(buildScoreSnapshot(snap, ScoreWindow::Integrated).lraLu));
}

int main() {
    using namespace audioplugins::common::analysis;

    PresetData preset;
    preset.bandRmsDb.fill(-18.f);
    preset.bandMinCorr.fill(0.6f);
    preset.bandTransientDb.fill(8.f);
    preset.overallRmsDb = -18.f;
    preset.overallMinCorr = 0.6f;

    // Warm-up case, band 3: avgDb=-20, peakDb=-14, secondsSinceReset below threshold.
    {
        AnalysisResult::Snapshot snap{};
        snap.avgRmsDbL[3] = -20.f; snap.avgRmsDbR[3] = -20.f;
        snap.peakRmsDbL[3] = -14.f; snap.peakRmsDbR[3] = -14.f;
        snap.secondsSinceReset = 0.5f;   // below kPercentileWarmupSec
        snap.lraLu = 0.f;                // not ready

        auto commonSnap = buildAnalysisSnapshot(snap, /*warmupSec=*/8.f);
        auto advice = deriveAdvice(commonSnap, preset);
        CHECK_MSG(std::abs(advice.eq[3].gainDb - (-1.000000f)) < 1e-3f,
                  "warm-up eq gain should match pre-migration inline formula");
        CHECK_MSG(std::abs(advice.limiter.targetLufsApprox - (-15.000000f)) < 1e-3f,
                  "limiter target should be flat (offset 0) when LRA isn't ready");
    }

    // Steady-state case, band 3: p50Db=-19, p95Db=-15, lraLu=15 (ready).
    {
        AnalysisResult::Snapshot snap{};
        snap.p50RmsDb[3] = -19.f; snap.p95RmsDb[3] = -15.f;
        snap.secondsSinceReset = 100.f;  // above kPercentileWarmupSec
        snap.lraLu = 15.f;

        auto commonSnap = buildAnalysisSnapshot(snap, /*warmupSec=*/8.f);
        auto advice = deriveAdvice(commonSnap, preset);
        CHECK_MSG(std::abs(advice.eq[3].gainDb - (-1.000000f)) < 1e-3f,
                  "steady-state eq gain should match pre-migration inline formula");
        CHECK_MSG(std::abs(advice.limiter.targetLufsApprox - (-14.100000f)) < 1e-3f,
                  "limiter target should include the LRA offset once ready");
    }

    // buildResonancePeaks() carries TrueSight's own live-detected resonances
    // (deriveAdvice() itself always leaves AdviceSet::resonances empty) into
    // Common's ResonancePeak shape, so the exported markdown's "Resonance EQ"
    // table isn't always empty -- covers the gap flagged in code review.
    {
        AnalysisResult::Snapshot snap{};
        snap.resonanceCount = 2;
        snap.resonanceFreqHz[0] = 120.f;  snap.resonanceQ[0] = 4.5f;  snap.resonanceGainDb[0] = -3.f;
        snap.resonanceFreqHz[1] = 2500.f; snap.resonanceQ[1] = 6.0f;  snap.resonanceGainDb[1] = -1.5f;

        const auto peaks = buildResonancePeaks(snap);
        CHECK_MSG(peaks.size() == 2, "should carry over exactly resonanceCount peaks");
        CHECK_MSG(std::abs(peaks[0].freqHz - 120.f) < 1e-3f, "peak 0 freq mismatch");
        CHECK_MSG(std::abs(peaks[0].q - 4.5f) < 1e-3f, "peak 0 Q mismatch");
        CHECK_MSG(std::abs(peaks[0].gainDb - (-3.f)) < 1e-3f, "peak 0 gain mismatch");
        CHECK_MSG(peaks[0].enabled, "carried-over peaks should default to enabled");
        CHECK_MSG(std::abs(peaks[1].freqHz - 2500.f) < 1e-3f, "peak 1 freq mismatch");
        CHECK_MSG(std::abs(peaks[1].q - 6.0f) < 1e-3f, "peak 1 Q mismatch");
        CHECK_MSG(std::abs(peaks[1].gainDb - (-1.5f)) < 1e-3f, "peak 1 gain mismatch");
    }

    // resonanceCount is clamped to AnalysisResult::maxResonances, same bound
    // the old (removed) generateMarkdown() used.
    {
        AnalysisResult::Snapshot snap{};
        snap.resonanceCount = AnalysisResult::maxResonances + 5;
        const auto peaks = buildResonancePeaks(snap);
        CHECK_MSG(peaks.size() == static_cast<size_t>(AnalysisResult::maxResonances),
                  "resonanceCount should be clamped to maxResonances");
    }

    // No detections -> no peaks (the common "silence" case).
    {
        AnalysisResult::Snapshot snap{};
        snap.resonanceCount = 0;
        const auto peaks = buildResonancePeaks(snap);
        CHECK_MSG(peaks.empty(), "zero resonanceCount should produce no peaks");
    }

    snapshot_contains_new_fields();
    silent_snapshot_leaves_new_fields_absent();
    score_snapshot_short_term_uses_3s_levels();
    score_snapshot_integrated_uses_average_levels();
    score_snapshot_lra_absent_until_ready();

    TEST_SUMMARY();
}
