#pragma once
#include <array>
#include <atomic>
#include "BandConfig.h"

// Written by the audio thread, read by the UI thread.
// Uses per-value atomics — slight tearing between bands is acceptable for a display.
struct AnalysisResult
{
    static constexpr int numBands = BandConfig::numBands;

    std::array<std::atomic<float>, numBands> rmsDbL;
    std::array<std::atomic<float>, numBands> rmsDbR;

    // Peak-hold RMS (dBFS) — reset when transport starts
    std::array<std::atomic<float>, numBands> peakRmsDbL;
    std::array<std::atomic<float>, numBands> peakRmsDbR;

    // Broadband RMS across all bands (dBFS)
    std::atomic<float> overallRmsDbL  { -100.f };
    std::atomic<float> overallRmsDbR  { -100.f };
    std::atomic<float> peakOverallDbL { -100.f };
    std::atomic<float> peakOverallDbR { -100.f };

    // Broadband RMS (dBFS) integrated since the last resetPeaks(), same window
    // as avgRmsDb*, and on a 3 s exponential window ("short-term"), same as shortRmsDb*.
    std::atomic<float> avgOverallRmsDbL   { -100.f };
    std::atomic<float> avgOverallRmsDbR   { -100.f };
    std::atomic<float> shortOverallRmsDbL { -100.f };
    std::atomic<float> shortOverallRmsDbR { -100.f };

    // Broadband mono compatibility — real-time (300 ms smoothed) and integrated since last reset
    std::atomic<float> overallCorrelation    { 1.f };
    std::atomic<float> integratedCorrelation { 1.f };

    // Pearson correlation between L and R per band: 1=mono-compatible, -1=full cancellation
    std::array<std::atomic<float>, numBands> correlation;

    // Long-term (integrated since last reset) average RMS per band — used for stable advice.
    std::array<std::atomic<float>, numBands> avgRmsDbL;
    std::array<std::atomic<float>, numBands> avgRmsDbR;

    // Per-band RMS (dBFS) on a 3 s exponential window of block power: the live
    // tonal balance the proximity score compares against a preset.
    std::array<std::atomic<float>, numBands> shortRmsDbL;
    std::array<std::atomic<float>, numBands> shortRmsDbR;

    // Per-band crest factor (peak/RMS ratio) expressed in dB — proxy for transient energy.
    // 0 dB = silence/DC, ~3 dB = sine, 10-20 dB = punchy/transient.
    std::array<std::atomic<float>, numBands> transientDbL;
    std::array<std::atomic<float>, numBands> transientDbR;

    // Per-band percentiles of per-block RMS (dBFS), integrated since last resetPeaks().
    // Used as a distribution-aware alternative to the avg/peak blend for advice reference levels.
    std::array<std::atomic<float>, numBands> p10RmsDb;
    std::array<std::atomic<float>, numBands> p50RmsDb;
    std::array<std::atomic<float>, numBands> p95RmsDb;

    // Elapsed playback time since last resetPeaks() (seconds) — gates percentile-based advice
    // until enough data has accumulated to be meaningful.
    std::atomic<float> secondsSinceReset { 0.f };

    // EBU R128 Loudness Range (LU), integrated since last resetIntegrated(). 0 = not enough data yet.
    std::atomic<float> lraLu { 0.f };

    // EBU R128 momentary / short-term / integrated loudness (LUFS), -70 = floor.
    std::atomic<float> momentaryLufs  { -70.f };
    std::atomic<float> shortTermLufs  { -70.f };
    std::atomic<float> integratedLufs { -70.f };
    // True peak since last resetIntegrated() (dBTP), -100 = floor.
    std::atomic<float> truePeakDbtp { -100.f };
    // Audio fed to the loudness meter since last resetIntegrated() (seconds),
    // silence included. Unrelated to secondsSinceReset, which follows resetPeaks().
    std::atomic<float> integratedSeconds { 0.f };

    // Marker for "no value" in plrDb / widthDb (silence).
    static constexpr float kAbsent = -1000.f;

    // Peak-to-loudness ratio: truePeakDbtp - integratedLufs (dB).
    std::atomic<float> plrDb { kAbsent };
    // Per-band stereo width 10*log10(side/mid) since last resetIntegrated(), -60..+20 dB.
    std::array<std::atomic<float>, numBands> widthDb;

    // Live (3 s) counterparts for the proximity score. Width: Side/Mid energies
    // on a 3 s exponential window per band (kAbsent until signal; like the band
    // levels it holds during the signal gate's silence). True peak: max over the
    // last 3-3.1 s (100 ms buckets). PLR: that peak minus shortTermLufs, published
    // on signal blocks only (frozen in silence, like the width). Width is
    // band-processing state (sliding, not reset); the peak hold and PLR restart
    // with resetIntegrated(), like the short-term loudness they pair with.
    std::array<std::atomic<float>, numBands> shortWidthDb;
    std::atomic<float> shortTruePeakDbtp { -100.f };
    std::atomic<float> shortPlrDb { kAbsent };

    // Detected spectral resonance peaks (cut suggestions). Published from the audio
    // thread (ResonanceWorker::pushSamples(), copying the background worker's latest
    // peak-pick result) so that, like the rest of this struct, only the audio thread
    // ever writes here. gainDb is always <= 0 (a suggested notch, never a boost).
    static constexpr int maxResonances = 8;
    std::array<std::atomic<float>, maxResonances> resonanceFreqHz;
    std::array<std::atomic<float>, maxResonances> resonanceQ;
    std::array<std::atomic<float>, maxResonances> resonanceGainDb;
    std::atomic<int> resonanceCount { 0 };

    AnalysisResult()
    {
        for (auto& a : rmsDbL)       a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : rmsDbR)       a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : peakRmsDbL)   a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : peakRmsDbR)   a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : correlation)  a.store (1.f,    std::memory_order_relaxed);
        for (auto& a : transientDbL) a.store (0.f,    std::memory_order_relaxed);
        for (auto& a : transientDbR) a.store (0.f,    std::memory_order_relaxed);
        for (auto& a : avgRmsDbL)    a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : avgRmsDbR)    a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : shortRmsDbL)  a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : shortRmsDbR)  a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : p10RmsDb)     a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : p50RmsDb)     a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : p95RmsDb)     a.store (-100.f, std::memory_order_relaxed);
        for (auto& a : widthDb)      a.store (kAbsent, std::memory_order_relaxed);
        for (auto& a : shortWidthDb) a.store (kAbsent, std::memory_order_relaxed);
        for (auto& a : resonanceFreqHz) a.store (0.f, std::memory_order_relaxed);
        for (auto& a : resonanceQ)      a.store (1.f, std::memory_order_relaxed);
        for (auto& a : resonanceGainDb) a.store (0.f, std::memory_order_relaxed);
    }

    AnalysisResult (const AnalysisResult&) = delete;
    AnalysisResult& operator= (const AnalysisResult&) = delete;

private:
    static std::array<float, numBands> absentBands() noexcept
    {
        std::array<float, numBands> a {};
        a.fill (kAbsent);
        return a;
    }
    static std::array<float, numBands> floorBands() noexcept
    {
        std::array<float, numBands> a {};
        a.fill (-100.f);
        return a;
    }

public:
    struct Snapshot
    {
        std::array<float, numBands> rmsDbL      {};
        std::array<float, numBands> rmsDbR      {};
        std::array<float, numBands> peakRmsDbL  {};
        std::array<float, numBands> peakRmsDbR  {};
        std::array<float, numBands> correlation {};
        std::array<float, numBands> transientDbL {};
        std::array<float, numBands> transientDbR {};
        std::array<float, numBands> avgRmsDbL    {};
        std::array<float, numBands> avgRmsDbR    {};
        std::array<float, numBands> p10RmsDb     {};
        std::array<float, numBands> p50RmsDb     {};
        std::array<float, numBands> p95RmsDb     {};
        std::array<float, numBands> shortRmsDbL = floorBands();
        std::array<float, numBands> shortRmsDbR = floorBands();

        float overallRmsDbL       { -100.f };
        float overallRmsDbR       { -100.f };
        float peakOverallDbL      { -100.f };
        float peakOverallDbR      { -100.f };
        float avgOverallRmsDbL    { -100.f };
        float avgOverallRmsDbR    { -100.f };
        float shortOverallRmsDbL  { -100.f };
        float shortOverallRmsDbR  { -100.f };
        float overallCorrelation    { 1.f };
        float integratedCorrelation { 1.f };
        float secondsSinceReset     { 0.f };
        float lraLu                 { 0.f };
        float momentaryLufs         { -70.f };
        float shortTermLufs         { -70.f };
        float integratedLufs        { -70.f };
        float truePeakDbtp          { -100.f };
        float plrDb                 { kAbsent };
        float integratedSeconds     { 0.f };
        std::array<float, numBands> widthDb = absentBands();
        std::array<float, numBands> shortWidthDb = absentBands();
        float shortTruePeakDbtp     { -100.f };
        float shortPlrDb            { kAbsent };

        std::array<float, maxResonances> resonanceFreqHz {};
        std::array<float, maxResonances> resonanceQ      {};
        std::array<float, maxResonances> resonanceGainDb {};
        int   resonanceCount { 0 };
    };

    Snapshot read() const noexcept
    {
        Snapshot s;
        for (size_t i = 0; i < static_cast<size_t> (numBands); ++i)
        {
            s.rmsDbL[i]      = rmsDbL[i].load      (std::memory_order_relaxed);
            s.rmsDbR[i]      = rmsDbR[i].load      (std::memory_order_relaxed);
            s.peakRmsDbL[i]   = peakRmsDbL[i].load   (std::memory_order_relaxed);
            s.peakRmsDbR[i]   = peakRmsDbR[i].load   (std::memory_order_relaxed);
            s.correlation[i]  = correlation[i].load  (std::memory_order_relaxed);
            s.transientDbL[i] = transientDbL[i].load (std::memory_order_relaxed);
            s.transientDbR[i] = transientDbR[i].load (std::memory_order_relaxed);
            s.avgRmsDbL[i]    = avgRmsDbL[i].load    (std::memory_order_relaxed);
            s.avgRmsDbR[i]    = avgRmsDbR[i].load    (std::memory_order_relaxed);
            s.p10RmsDb[i]     = p10RmsDb[i].load     (std::memory_order_relaxed);
            s.p50RmsDb[i]     = p50RmsDb[i].load     (std::memory_order_relaxed);
            s.p95RmsDb[i]     = p95RmsDb[i].load     (std::memory_order_relaxed);
            s.widthDb[i]      = widthDb[i].load      (std::memory_order_relaxed);
            s.shortWidthDb[i] = shortWidthDb[i].load (std::memory_order_relaxed);
            s.shortRmsDbL[i]  = shortRmsDbL[i].load  (std::memory_order_relaxed);
            s.shortRmsDbR[i]  = shortRmsDbR[i].load  (std::memory_order_relaxed);
        }
        s.overallRmsDbL          = overallRmsDbL         .load (std::memory_order_relaxed);
        s.overallRmsDbR          = overallRmsDbR         .load (std::memory_order_relaxed);
        s.peakOverallDbL         = peakOverallDbL        .load (std::memory_order_relaxed);
        s.peakOverallDbR         = peakOverallDbR        .load (std::memory_order_relaxed);
        s.avgOverallRmsDbL       = avgOverallRmsDbL      .load (std::memory_order_relaxed);
        s.avgOverallRmsDbR       = avgOverallRmsDbR      .load (std::memory_order_relaxed);
        s.shortOverallRmsDbL     = shortOverallRmsDbL    .load (std::memory_order_relaxed);
        s.shortOverallRmsDbR     = shortOverallRmsDbR    .load (std::memory_order_relaxed);
        s.overallCorrelation     = overallCorrelation    .load (std::memory_order_relaxed);
        s.integratedCorrelation  = integratedCorrelation .load (std::memory_order_relaxed);
        s.secondsSinceReset      = secondsSinceReset     .load (std::memory_order_relaxed);
        s.lraLu                  = lraLu                 .load (std::memory_order_relaxed);

        s.momentaryLufs  = momentaryLufs  .load (std::memory_order_relaxed);
        s.shortTermLufs  = shortTermLufs  .load (std::memory_order_relaxed);
        s.integratedLufs = integratedLufs .load (std::memory_order_relaxed);
        s.truePeakDbtp   = truePeakDbtp   .load (std::memory_order_relaxed);
        s.plrDb          = plrDb          .load (std::memory_order_relaxed);
        s.integratedSeconds = integratedSeconds.load (std::memory_order_relaxed);
        s.shortTruePeakDbtp = shortTruePeakDbtp.load (std::memory_order_relaxed);
        s.shortPlrDb        = shortPlrDb       .load (std::memory_order_relaxed);

        for (int i = 0; i < maxResonances; ++i)
        {
            s.resonanceFreqHz[static_cast<size_t> (i)] = resonanceFreqHz[static_cast<size_t> (i)].load (std::memory_order_relaxed);
            s.resonanceQ[static_cast<size_t> (i)]      = resonanceQ[static_cast<size_t> (i)].load      (std::memory_order_relaxed);
            s.resonanceGainDb[static_cast<size_t> (i)] = resonanceGainDb[static_cast<size_t> (i)].load (std::memory_order_relaxed);
        }
        s.resonanceCount = resonanceCount.load (std::memory_order_relaxed);
        return s;
    }
};
