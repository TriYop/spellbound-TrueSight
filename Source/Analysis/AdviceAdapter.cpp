#include "AdviceAdapter.h"
#include "BandConfig.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace
{
// nullopt at or below the floor marker, or when not finite.
std::optional<float> measured (float value, float floor) noexcept
{
    if (! std::isfinite (value) || value <= floor)
        return std::nullopt;
    return value;
}

float meanDb (float l, float r) noexcept { return (l + r) * 0.5f; }
}

audioplugins::common::analysis::AnalysisSnapshot buildAnalysisSnapshot (
    const AnalysisResult::Snapshot& snap, float warmupSec)
{
    using audioplugins::common::analysis::AnalysisSnapshot;
    AnalysisSnapshot out;

    const bool pctReady = snap.secondsSinceReset >= warmupSec;

    for (int i = 0; i < BandConfig::numBands; ++i)
    {
        const float avgDb = (snap.avgRmsDbL[i]  + snap.avgRmsDbR[i])  * 0.5f;
        const float maxDb = (snap.peakRmsDbL[i] + snap.peakRmsDbR[i]) * 0.5f;

        auto& band = out.bands[static_cast<size_t> (i)];
        band.avgRmsDb  = avgDb;
        band.peakRmsDb = maxDb;
        // During warm-up, feed avg/peak into the p50/p95 slots so Common's
        // fixed (p50+p95)/2 formula reproduces this UI's pre-migration
        // warm-up blend exactly -- see this task's header note.
        band.p50RmsDb    = pctReady ? snap.p50RmsDb[i] : avgDb;
        band.p95RmsDb    = pctReady ? snap.p95RmsDb[i] : maxDb;
        band.p10RmsDb    = snap.p10RmsDb[i];
        band.correlation = snap.correlation[i];
        band.crestDb     = (snap.transientDbL[i] + snap.transientDbR[i]) * 0.5f;
        band.widthDb     = measured (snap.widthDb[static_cast<size_t> (i)], AnalysisResult::kAbsent);
    }

    out.overallAvgDb  = (snap.overallRmsDbL  + snap.overallRmsDbR)  * 0.5f;
    out.overallPeakDb = (snap.peakOverallDbL + snap.peakOverallDbR) * 0.5f;
    out.overallCorr   = snap.overallCorrelation;
    // Neutral point (12 LU) zeroes deriveAdvice's LRA offset term when not
    // ready, matching the old `lraReady` gate exactly -- see header note.
    out.lraLu = snap.lraLu > 0.f ? snap.lraLu : 12.f;

    out.integratedLufs = measured (snap.integratedLufs, -70.f);
    out.shortTermLufs  = measured (snap.shortTermLufs,  -70.f);
    out.truePeakDbtp   = measured (snap.truePeakDbtp,  -100.f);
    out.plrDb          = measured (snap.plrDb, AnalysisResult::kAbsent);

    return out;
}

audioplugins::common::analysis::AnalysisSnapshot buildScoreSnapshot (
    const AnalysisResult::Snapshot& snap, const ScoreWindow window)
{
    auto out = buildAnalysisSnapshot (snap, /*warmupSec=*/0.f);
    const bool shortTerm = window == ScoreWindow::ShortTerm;

    for (size_t i = 0; i < static_cast<size_t> (BandConfig::numBands); ++i)
        out.bands[i].avgRmsDb = shortTerm ? meanDb (snap.shortRmsDbL[i], snap.shortRmsDbR[i])
                                          : meanDb (snap.avgRmsDbL[i],   snap.avgRmsDbR[i]);
    out.overallAvgDb = shortTerm ? meanDb (snap.shortOverallRmsDbL, snap.shortOverallRmsDbR)
                                 : meanDb (snap.avgOverallRmsDbL,   snap.avgOverallRmsDbR);
    if (shortTerm)
    {
        for (size_t i = 0; i < static_cast<size_t> (BandConfig::numBands); ++i)
            out.bands[i].widthDb = measured (snap.shortWidthDb[i], AnalysisResult::kAbsent);
        out.plrDb = measured (snap.shortPlrDb, AnalysisResult::kAbsent);
    }
    // LRA stays integrated in both windows: it is the spread of the short-term
    // loudness over the whole take, and a 3 s window holds a single short-term
    // value, so a "3 s LRA" would always read ~0.
    out.lraLu = snap.lraLu > 0.f ? snap.lraLu : std::numeric_limits<float>::quiet_NaN();
    return out;
}

std::vector<audioplugins::common::analysis::ResonancePeak> buildResonancePeaks (
    const AnalysisResult::Snapshot& snap)
{
    using audioplugins::common::analysis::ResonancePeak;
    std::vector<ResonancePeak> out;

    // Same clamp the old (removed) generateMarkdown() used before iterating
    // snap.resonance* -- resonanceCount is published from the audio thread
    // (ResonanceWorker::pushSamples()) and isn't otherwise bounds-checked.
    const int count = std::clamp (snap.resonanceCount, 0, AnalysisResult::maxResonances);
    out.reserve (static_cast<size_t> (count));

    for (int i = 0; i < count; ++i)
    {
        const auto bi = static_cast<size_t> (i);
        out.push_back ({ snap.resonanceFreqHz[bi], snap.resonanceQ[bi], snap.resonanceGainDb[bi],
                          /*enabled=*/true, /*prominenceDb=*/0.f });
    }

    return out;
}
