#include "Analysis/AnalyserEngine.h"
#include "test_runner.h"
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <random>
#include <string>
#include <vector>

// Allocation counter for process_does_not_allocate. thread_local: only the
// calling ("audio") thread counts, not the resonance worker's own thread.
static thread_local std::size_t gAllocations = 0;

void* operator new (std::size_t size)
{
    ++gAllocations;
    if (void* p = std::malloc (size != 0 ? size : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size) { return operator new (size); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int    kBlock      = 256;

// Feeds `seconds` of audio in kBlock frames; gen(frameIndex, l, r) fills one frame.
template <typename Gen>
void feed (AnalyserEngine& engine, double seconds, Gen&& gen)
{
    std::vector<float> left (kBlock), right (kBlock);
    const float* channels[2] = { left.data(), right.data() };
    const int blocks = static_cast<int> (seconds * kSampleRate / kBlock);
    int frame = 0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < kBlock; ++i, ++frame)
            gen (frame, left[static_cast<size_t> (i)], right[static_cast<size_t> (i)]);
        engine.processLoudness (channels, 2, kBlock);   // same order as run()
        engine.process (channels, 2, kBlock);
    }
}

void sineMinus23 (int frame, float& l, float& r)
{
    l = r = std::pow (10.f, -23.f / 20.f)
          * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * 1000.0 * frame / kSampleRate));
}

struct IndependentNoise
{
    std::mt19937 rng { 1234 };
    std::uniform_real_distribution<float> dist { -0.3f, 0.3f };
    void operator() (int, float& l, float& r) { l = dist (rng); r = dist (rng); }
};

bool near (float value, float expected, float tolerance) { return std::abs (value - expected) <= tolerance; }

void sine_minus23dbfs_stereo_integrates_to_minus23()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 10.0, sineMinus23);
    const auto s = engine.result.read();

    CHECK_MSG (near (s.integratedLufs, -23.f, 0.2f), ("integrated " + std::to_string (s.integratedLufs)).c_str());
    CHECK_MSG (near (s.momentaryLufs, -23.f, 0.2f), ("momentary " + std::to_string (s.momentaryLufs)).c_str());
    CHECK_MSG (near (s.shortTermLufs, -23.f, 0.2f), ("short-term " + std::to_string (s.shortTermLufs)).c_str());
    CHECK_MSG (near (s.truePeakDbtp, -23.f, 0.2f), ("true peak " + std::to_string (s.truePeakDbtp)).c_str());
    CHECK_MSG (near (s.plrDb, s.truePeakDbtp - s.integratedLufs, 0.01f), ("plr " + std::to_string (s.plrDb)).c_str());
}

void checkFloorValues (const AnalysisResult::Snapshot& s)
{
    CHECK (s.momentaryLufs == -70.f);
    CHECK (s.shortTermLufs == -70.f);
    CHECK (s.integratedLufs == -70.f);
    CHECK (s.truePeakDbtp == -100.f);
    CHECK (s.plrDb == -1000.f);
    for (float w : s.widthDb) CHECK (w == -1000.f);
}

void silence_gives_floor_values_and_absent_plr_and_width()
{
    AnalyserEngine engine;
    checkFloorValues (engine.result.read());   // defaults
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 4.0, [] (int, float& l, float& r) { l = r = 0.f; });
    checkFloorValues (engine.result.read());
}

void dual_mono_width_is_minus60_in_populated_bands()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    IndependentNoise noise;
    feed (engine, 2.0, [&] (int f, float& l, float& r) { noise (f, l, r); r = l; });
    for (float w : engine.result.read().widthDb)
        CHECK_MSG (w == -60.f, ("dual mono width " + std::to_string (w)).c_str());
}

void independent_noise_width_above_minus10_in_mid_bands()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 2.0, IndependentNoise {});
    const auto s = engine.result.read();
    for (size_t i = 2; i <= 4; ++i)
        CHECK_MSG (s.widthDb[i] > -10.f, ("noise width " + std::to_string (s.widthDb[i])).c_str());
}

void reset_integrated_clears_true_peak()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 4.0, IndependentNoise {});
    CHECK (engine.result.read().truePeakDbtp > -20.f);
    CHECK (engine.result.read().integratedLufs > -40.f);

    engine.resetIntegrated();
    checkFloorValues (engine.result.read());   // published immediately
    CHECK (engine.result.read().integratedSeconds == 0.f);
    CHECK (engine.result.read().lraLu == 0.f);

    feed (engine, 1.0, sineMinus23);           // accumulators really restarted
    const auto s = engine.result.read();
    CHECK_MSG (near (s.truePeakDbtp, -23.f, 0.5f), ("true peak " + std::to_string (s.truePeakDbtp)).c_str());
    CHECK_MSG (near (s.integratedLufs, -23.f, 0.5f), ("integrated " + std::to_string (s.integratedLufs)).c_str());
}

void reset_integrated_restarts_width()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    IndependentNoise noise;
    feed (engine, 4.0, noise);
    engine.resetIntegrated();
    feed (engine, 1.0, [&] (int f, float& l, float& r) { noise (f, l, r); r = l; });
    // Not exactly -60: the crossover tails still hold some of the old side signal.
    // Without the reset the 4 s of noise would keep every band near 0 dB.
    for (float w : engine.result.read().widthDb)
        CHECK_MSG (w < -10.f, ("width after reset " + std::to_string (w)).c_str());
}

void reset_peaks_keeps_integrated_true_peak_and_width()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 4.0, IndependentNoise {});
    const auto before = engine.result.read();

    engine.resetPeaks();
    const auto after = engine.result.read();
    CHECK (after.integratedLufs == before.integratedLufs);
    CHECK (after.truePeakDbtp == before.truePeakDbtp);
    CHECK (after.integratedSeconds == before.integratedSeconds);
    CHECK (after.widthDb == before.widthDb);

    feed (engine, 0.1, [] (int, float& l, float& r) { l = r = 0.f; });
    CHECK (near (engine.result.read().truePeakDbtp, before.truePeakDbtp, 0.01f));
    CHECK (near (engine.result.read().integratedLufs, before.integratedLufs, 0.2f));
}

void silence_after_signal_floors_momentary_and_short_term_only()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 5.0, sineMinus23);
    const auto loud = engine.result.read();

    // run() keeps feeding loudness while the signal gate skips process().
    std::vector<float> zero (kBlock, 0.f);
    const float* channels[2] = { zero.data(), zero.data() };
    for (int b = 0; b < static_cast<int> (5.0 * kSampleRate / kBlock); ++b)
        engine.processLoudness (channels, 2, kBlock);

    const auto s = engine.result.read();
    CHECK_MSG (s.momentaryLufs == -70.f, ("momentary " + std::to_string (s.momentaryLufs)).c_str());
    CHECK_MSG (s.shortTermLufs == -70.f, ("short-term " + std::to_string (s.shortTermLufs)).c_str());
    CHECK_MSG (near (s.integratedLufs, loud.integratedLufs, 0.2f), ("integrated " + std::to_string (s.integratedLufs)).c_str());
    // Held, never lowered; the cut itself is a step that may interpolate a bit higher.
    CHECK_MSG (s.truePeakDbtp >= loud.truePeakDbtp && s.truePeakDbtp < loud.truePeakDbtp + 1.f,
               ("true peak " + std::to_string (s.truePeakDbtp)).c_str());
    CHECK_MSG (near (s.integratedSeconds, 10.f, 0.02f), ("seconds " + std::to_string (s.integratedSeconds)).c_str());
}

void process_alone_does_not_feed_loudness()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    std::vector<float> half (kBlock, 0.5f);
    const float* channels[2] = { half.data(), half.data() };
    for (int b = 0; b < 200; ++b)
        engine.process (channels, 2, kBlock);

    const auto s = engine.result.read();
    CHECK (s.truePeakDbtp == -100.f);
    CHECK (s.integratedSeconds == 0.f);
}

void default_snapshot_has_absent_width()
{
    for (float w : AnalysisResult::Snapshot {}.widthDb) CHECK (w == -1000.f);
}

void integrated_overall_level_is_the_broadband_rms_since_reset_peaks()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    feed (engine, 4.0, sineMinus23);   // -23 dBFS peak sine: RMS -26.03 dBFS
    const auto s = engine.result.read();
    CHECK_MSG (near (s.avgOverallRmsDbL, -26.03f, 0.1f), ("avg overall L " + std::to_string (s.avgOverallRmsDbL)).c_str());
    CHECK_MSG (near (s.avgOverallRmsDbR, -26.03f, 0.1f), ("avg overall R " + std::to_string (s.avgOverallRmsDbR)).c_str());
    engine.resetPeaks();
    CHECK (engine.result.read().avgOverallRmsDbL == -100.f);
    CHECK (AnalysisResult::Snapshot {}.avgOverallRmsDbL == -100.f);
}

// 3 s exponential window on block power, broadband and per band.
void short_term_levels_follow_a_3s_window()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    IndependentNoise loud;
    feed (engine, 10.0, loud);
    const auto steady = engine.result.read();
    for (size_t i = 1; i <= 5; ++i)
    {
        const float shortDb = 0.5f * (steady.shortRmsDbL[i] + steady.shortRmsDbR[i]);
        const float avgDb   = 0.5f * (steady.avgRmsDbL[i] + steady.avgRmsDbR[i]);
        CHECK_MSG (near (shortDb, avgDb, 0.5f), ("band " + std::to_string (i) + " short " + std::to_string (shortDb)
                                                  + " avg " + std::to_string (avgDb)).c_str());
    }

    IndependentNoise quiet;
    feed (engine, 3.0, [&] (int f, float& l, float& r) { quiet (f, l, r); l *= 0.1f; r *= 0.1f; });
    const auto after = engine.result.read();
    // One time constant after a -20 dB step: 10*log10(e^-1 + 0.01*(1 - e^-1)) = -4.27 dB.
    const float drop = after.shortOverallRmsDbL - steady.shortOverallRmsDbL;
    CHECK_MSG (near (drop, -4.27f, 0.5f), ("short-term drop " + std::to_string (drop)).c_str());
    CHECK (AnalysisResult::Snapshot {}.shortOverallRmsDbL == -100.f);
    CHECK (AnalysisResult::Snapshot {}.shortRmsDbL[0] == -100.f);
}

// Live score inputs: 3 s Side/Mid width per band, 3 s true-peak hold and the
// short-term PLR built from it.
void short_term_width_follows_the_last_3s()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    CHECK (AnalysisResult::Snapshot {}.shortWidthDb[3] == AnalysisResult::kAbsent);
    IndependentNoise noise;
    feed (engine, 10.0, [&] (int f, float& l, float& r) { noise (f, l, r); r = l; });   // dual mono
    for (float w : engine.result.read().shortWidthDb)
        CHECK_MSG (near (w, -60.f, 0.5f), ("short width mono " + std::to_string (w)).c_str());

    feed (engine, 10.0, noise);   // independent channels: wide
    const auto s = engine.result.read();
    for (size_t i = 2; i <= 4; ++i)
    {
        CHECK_MSG (s.shortWidthDb[i] > -3.f, ("short width " + std::to_string (s.shortWidthDb[i])).c_str());
        CHECK_MSG (s.shortWidthDb[i] > s.widthDb[i] + 1.f, "integrated width still remembers the mono half");
    }
    engine.resetIntegrated();
    CHECK_MSG (engine.result.read().shortWidthDb[3] != AnalysisResult::kAbsent,
               "the 3 s window slides, it does not follow resetIntegrated()");
}

void short_term_true_peak_holds_3s_and_gives_short_plr()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    CHECK (AnalysisResult::Snapshot {}.shortPlrDb == AnalysisResult::kAbsent);
    CHECK (AnalysisResult::Snapshot {}.shortTruePeakDbtp == -100.f);
    const auto sineAt = [] (float peakDb)
    {
        return [peakDb] (int frame, float& l, float& r)
        {
            l = r = std::pow (10.f, peakDb / 20.f)
                  * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * 1000.0 * frame / kSampleRate));
        };
    };
    feed (engine, 6.0, sineAt (-3.f));
    feed (engine, 1.0, sineAt (-9.f));
    auto s = engine.result.read();
    CHECK_MSG (near (s.shortTruePeakDbtp, -3.f, 0.3f), ("held peak " + std::to_string (s.shortTruePeakDbtp)).c_str());

    feed (engine, 3.5, sineAt (-9.f));
    s = engine.result.read();
    CHECK_MSG (near (s.shortTruePeakDbtp, -9.f, 0.3f), ("released peak " + std::to_string (s.shortTruePeakDbtp)).c_str());
    CHECK_MSG (near (s.shortPlrDb, s.shortTruePeakDbtp - s.shortTermLufs, 0.01f), "short PLR = 3 s peak - short-term LUFS");
    CHECK_MSG (near (s.shortPlrDb, 0.f, 0.6f), ("short plr " + std::to_string (s.shortPlrDb)).c_str());
    // Integrated: peak -3 dBTP vs ~-4.7 LUFS over both parts (-9 dB stays above the relative gate).
    CHECK_MSG (s.plrDb > s.shortPlrDb + 1.f, ("integrated plr keeps the loud peak " + std::to_string (s.plrDb)).c_str());

    engine.resetIntegrated();
    s = engine.result.read();
    CHECK (s.shortTruePeakDbtp == -100.f);
    CHECK (s.shortPlrDb == AnalysisResult::kAbsent);
}

void process_does_not_allocate()
{
    AnalyserEngine engine;
    engine.prepare (kSampleRate, kBlock, 2);
    std::vector<float> left (kBlock, 0.25f), right (kBlock, -0.1f);
    const float* channels[2] = { left.data(), right.data() };

    const auto probe = gAllocations;
    operator delete (operator new (1));
    CHECK (gAllocations == probe + 1);   // the counter is really hooked in

    const auto before = gAllocations;
    for (int b = 0; b < 1000; ++b)   // crosses loudness hops and resonance hops
    {
        engine.processLoudness (channels, 2, kBlock);
        engine.process (channels, 2, kBlock);
        if (b == 500) { engine.resetPeaks(); engine.resetIntegrated(); }   // also called from run()
    }
    const auto count = gAllocations - before;
    CHECK_MSG (count == 0, ("allocations " + std::to_string (count)).c_str());
}
} // namespace

int main()
{
    AnalyserEngine engine;
    engine.prepare(48000.0, 512, 2);

    // 1 kHz sine at -6 dBFS on both channels, in-phase (correlation should be ~1).
    constexpr int n = 512;
    std::vector<float> left(n), right(n);
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.5f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 48000.0f);
        left[i] = s;
        right[i] = s;
    }
    const float* channels[2] = { left.data(), right.data() };

    for (int block = 0; block < 200; ++block)   // warm up the smoothers
        engine.process(channels, 2, n);

    const auto snap = engine.result.read();

    std::string msg1 = "expected overall RMS near -6 dBFS, got " + std::to_string(snap.overallRmsDbL);
    CHECK_MSG(snap.overallRmsDbL > -12.f && snap.overallRmsDbL < -3.f, msg1.c_str());

    std::string msg2 = "expected near-perfect L/R correlation for in-phase input, got "
                       + std::to_string(snap.overallCorrelation);
    CHECK_MSG(snap.overallCorrelation > 0.99f, msg2.c_str());

    // Regression for the C1 finding (final whole-branch review): prepare() sizes
    // scratch buffers to maxBlockSize, but a host (concretely LV2, where
    // lv2_set_options() can raise the effective block size without a
    // deactivate/activate cycle) may later call process() with more frames than
    // that. Without the defensive clamp in AnalyserEngine::process(), this writes
    // past monoScratch_/splitterInput_/splitterBands_ (heap-buffer-overflow,
    // reproduced under ASAN). This test doesn't need ASAN itself -- it just
    // exercises the code path so a build with ASAN (CI or local) would catch a
    // regression if the clamp were ever removed.
    {
        AnalyserEngine smallEngine;
        smallEngine.prepare(48000.0, 256, 2);

        constexpr int bigN = 1024;
        std::vector<float> bigLeft(bigN), bigRight(bigN);
        for (int i = 0; i < bigN; ++i)
        {
            const float s = 0.5f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 48000.0f);
            bigLeft[i] = s;
            bigRight[i] = s;
        }
        const float* bigChannels[2] = { bigLeft.data(), bigRight.data() };

        // Must not crash/corrupt memory even though bigN > the 256-frame block
        // size prepare() sized the scratch buffers for.
        smallEngine.process(bigChannels, 2, bigN);

        const auto smallSnap = smallEngine.result.read();
        CHECK_MSG(std::isfinite(smallSnap.overallRmsDbL),
                   "expected finite overall RMS after an oversized process() call");
    }

    sine_minus23dbfs_stereo_integrates_to_minus23();
    silence_gives_floor_values_and_absent_plr_and_width();
    dual_mono_width_is_minus60_in_populated_bands();
    independent_noise_width_above_minus10_in_mid_bands();
    reset_integrated_clears_true_peak();
    reset_integrated_restarts_width();
    reset_peaks_keeps_integrated_true_peak_and_width();
    silence_after_signal_floors_momentary_and_short_term_only();
    process_alone_does_not_feed_loudness();
    default_snapshot_has_absent_width();
    process_does_not_allocate();
    integrated_overall_level_is_the_broadband_rms_since_reset_peaks();
    short_term_levels_follow_a_3s_window();
    short_term_width_follows_the_last_3s();
    short_term_true_peak_holds_3s_and_gives_short_plr();

    TEST_SUMMARY();
}
