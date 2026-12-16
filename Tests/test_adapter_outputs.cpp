// The adapter's DPF output parameters, driven through DPF's own PluginExporter.
#include "TrueSightPluginAdapter.h"
#include "preset_fixtures.h"
#include "src/DistrhoPluginInternal.hpp"
#include "test_runner.h"
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

USE_NAMESPACE_DISTRHO

namespace {
constexpr uint32_t kBlock = 512;
constexpr uint32_t kOutputs[] = { kParameterLufsM, kParameterLufsS, kParameterLufsI,
                                  kParameterTruePeak, kParameterCorrelation, kParameterScore };

void setEnv (const char* key, const std::string& value)
{
#if defined(_WIN32)
    _putenv_s (key, value.c_str());
#else
    setenv (key, value.c_str(), 1);
#endif
}

// XDG/HOME point into a temp dir: the real user library is never read for the
// selection these tests rely on.
struct Env
{
    TempLibrary tmp { "adapter_outputs" };
    Env()
    {
        const std::string root = tmp.root.string();
        setEnv ("HOME", root);
        setEnv ("XDG_DATA_HOME", root + "/data");
        setEnv ("LOCALAPPDATA", root + "/local");   // Windows user dir
        TempLibrary::write (audioplugins::common::analysis::currentDirs().userPresets(), "Alpha");
        d_nextBufferSize = kBlock;
        d_nextSampleRate = 48000.0;
    }
};

struct Host
{
    Env env;
    PluginExporter plugin { nullptr, nullptr, nullptr, nullptr };

    TrueSightPluginAdapter& adapter()
    {
        return *static_cast<TrueSightPluginAdapter*> (plugin.getInstancePointer());
    }
    AnalysisResult& result()
    {
        return const_cast<AnalysisResult&> (adapter().getAnalysisResult());
    }
    float value (uint32_t i) { return plugin.getParameterValue (i); }
};
}

static void output_parameters_have_output_hint()
{
    Host h;
    CHECK (kParameterPresetIndex == 0);
    CHECK (! h.plugin.isParameterOutput (kParameterPresetIndex));
    CHECK (h.plugin.getParameterCount() == 7);
    uint32_t expected = 1;
    for (const uint32_t i : kOutputs)
    {
        CHECK (i == expected++);
        CHECK (h.plugin.isParameterOutput (i));
        CHECK (! h.plugin.getParameterSymbol (i).isEmpty());
    }
}

static void ranges_match_spec()
{
    Host h;
    const auto is = [&] (uint32_t i, float lo, float hi)
    {
        const auto& r = h.plugin.getParameterRanges (i);
        return r.min == lo && r.max == hi && r.def >= lo && r.def <= hi;
    };
    CHECK (is (kParameterLufsM, -70.f, 10.f));
    CHECK (is (kParameterLufsS, -70.f, 10.f));
    CHECK (is (kParameterLufsI, -70.f, 10.f));
    CHECK (is (kParameterTruePeak, -100.f, 6.f));
    CHECK (is (kParameterCorrelation, -1.f, 1.f));
    CHECK (is (kParameterScore, -1.f, 100.f));
}

static void values_follow_analysis_result()
{
    Host h;
    h.result().momentaryLufs.store (-12.f);
    h.result().shortTermLufs.store (-13.f);
    h.result().integratedLufs.store (-14.f);
    h.result().truePeakDbtp.store (-0.5f);
    h.result().overallCorrelation.store (0.25f);
    h.adapter().setScoreOverall (82.f);
    CHECK (h.value (kParameterLufsM) == -12.f);
    CHECK (h.value (kParameterLufsS) == -13.f);
    CHECK (h.value (kParameterLufsI) == -14.f);
    CHECK (h.value (kParameterTruePeak) == -0.5f);
    CHECK (h.value (kParameterCorrelation) == 0.25f);
    CHECK (h.value (kParameterScore) == 82.f);
}

static void out_of_range_and_non_finite_values_are_bounded()
{
    Host h;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    h.result().momentaryLufs.store (nan);
    h.result().shortTermLufs.store (40.f);
    h.result().integratedLufs.store (-std::numeric_limits<float>::infinity());
    h.result().truePeakDbtp.store (nan);
    h.result().overallCorrelation.store (nan);
    h.adapter().setScoreOverall (nan);
    CHECK (h.value (kParameterLufsM) == -70.f);
    CHECK (h.value (kParameterLufsS) == 10.f);
    CHECK (h.value (kParameterLufsI) == -70.f);
    CHECK (h.value (kParameterTruePeak) == -100.f);
    CHECK (h.value (kParameterCorrelation) == 1.f);
    CHECK (h.value (kParameterScore) == -1.f);
    h.adapter().setScoreOverall (130.f);
    CHECK (h.value (kParameterScore) == 100.f);
    h.adapter().setScoreOverall (-0.5f);
    CHECK (h.value (kParameterScore) == -1.f);
}

static void silence_values_are_finite()
{
    Host h;
    std::vector<float> in (kBlock, 0.f), out (kBlock, 0.f);
    const float* ins[] = { in.data(), in.data() };
    float* outs[] = { out.data(), out.data() };
    h.plugin.activate();
    for (int b = 0; b < 400; ++b)   // > 4 s, past the short-term window
        h.plugin.run (ins, outs, kBlock);
    CHECK (h.value (kParameterLufsM) == -70.f);
    CHECK (h.value (kParameterLufsS) == -70.f);
    CHECK (h.value (kParameterLufsI) == -70.f);
    CHECK (h.value (kParameterTruePeak) == -100.f);
    CHECK (std::isfinite (h.value (kParameterCorrelation)));
    CHECK (h.value (kParameterScore) == -1.f);
    h.plugin.deactivate();
}

static void score_is_minus1_without_preset()
{
    Host h;
    CHECK_MSG (h.value (kParameterScore) == -1.f, "no UI has published a score yet");
    h.adapter().setScoreOverall (50.f);
    CHECK (h.value (kParameterScore) == 50.f);
    h.plugin.setState ("preset", "Not Installed");
    CHECK (h.adapter().getSelectedPresetIndex() == -1);
    CHECK (h.value (kParameterScore) == -1.f);
}

static void writes_to_outputs_are_ignored()
{
    Host h;
    h.result().momentaryLufs.store (-20.f);
    for (const uint32_t i : kOutputs)
        h.plugin.setParameterValue (i, 0.f);
    CHECK (h.value (kParameterLufsM) == -20.f);
    CHECK (h.value (kParameterScore) == -1.f);
    CHECK (h.adapter().getSelectedPresetIndex() >= 0);
}

static void runBlocks (Host& h, int blocks, float level)
{
    std::vector<float> in (kBlock), out (kBlock);
    for (uint32_t i = 0; i < kBlock; ++i)
        in[i] = level * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 1000.0 * i / 48000.0));
    const float* ins[] = { in.data(), in.data() };
    float* outs[] = { out.data(), out.data() };
    for (int b = 0; b < blocks; ++b)
        h.plugin.run (ins, outs, kBlock);
}

// The UI only raises a flag; run() resets both the peaks and the integrated values.
static void reset_request_is_applied_by_the_next_run()
{
    Host h;
    h.plugin.activate();
    runBlocks (h, 200, 0.5f);                          // ~2 s
    CHECK (h.value (kParameterLufsI) > -70.f);
    CHECK (h.adapter().getAnalysisResult().read().secondsSinceReset > 1.f);

    h.adapter().requestReset();
    CHECK_MSG (h.value (kParameterLufsI) > -70.f, "nothing happens outside run()");
    runBlocks (h, 1, 0.5f);
    const auto s = h.adapter().getAnalysisResult().read();
    CHECK (h.value (kParameterLufsI) == -70.f);
    CHECK (s.integratedSeconds < 0.02f);
    CHECK (s.secondsSinceReset < 0.02f);
    h.plugin.deactivate();
}

static void rescan_keeps_the_selected_preset_by_name()
{
    Host h;
    const auto dir = audioplugins::common::analysis::currentDirs().userPresets();
    CHECK (h.adapter().getSelectedPresetIndex() == 0);   // Alpha
    TempLibrary::write (dir, "Aardvark");                // sorts before Alpha
    h.adapter().rescanPresets();
    const auto v = h.adapter().getPresetView();
    CHECK (v.list && v.list->size() == 2);
    CHECK (v.index == 1 && (*v.list)[1].name == "Alpha");
    CHECK (h.adapter().getSelectedPresetIndex() == 1);
}

static void language_state_round_trips()
{
    Host h;
    CHECK (h.adapter().getLanguageState() == "");
    h.plugin.setState ("lang", "fr");
    CHECK (h.adapter().getLanguageState() == "fr");
    CHECK (std::string (h.plugin.getStateValue ("lang").buffer()) == "fr");
    h.plugin.setState ("lang", "xx");                    // junk ignored
    CHECK (h.adapter().getLanguageState() == "fr");
}

// run()'s signal gate stops band processing in silence; the short-term PLR
// (3 s peak hold - short-term LUFS) must freeze with the other 3 s meters
// instead of inflating while the loudness falls and the peak is still held.
static void short_term_plr_freezes_in_silence()
{
    Host h;
    h.plugin.activate();
    runBlocks (h, 400, 0.5f);                          // ~4.3 s of signal
    const float before = h.adapter().getAnalysisResult().read().shortPlrDb;
    CHECK_MSG (before != AnalysisResult::kAbsent, "measured during signal");
    for (int b = 0; b < 12; ++b)                       // up to ~3.2 s of silence
    {
        runBlocks (h, 25, 0.f);
        const float now = h.adapter().getAnalysisResult().read().shortPlrDb;
        CHECK_MSG (now == before, ("short PLR moved in silence: " + std::to_string (now)).c_str());
    }
    h.plugin.deactivate();
}

// clap-validator param-set-events: a host write must read back, even when the
// (here one-preset) library clamps the selection.
static void preset_parameter_reads_back_host_write()
{
    Host h;
    CHECK (h.value (kParameterPresetIndex) == 0.f);
    h.plugin.setParameterValue (kParameterPresetIndex, 517.f);
    CHECK (h.value (kParameterPresetIndex) == 517.f);
    CHECK (h.adapter().getSelectedPresetIndex() == 0);   // Alpha, clamped
    h.plugin.setParameterValue (kParameterPresetIndex, 5000.f);
    CHECK (h.value (kParameterPresetIndex) == static_cast<float> (kMaxPresetIndex));
}

int main()
{
    preset_parameter_reads_back_host_write();
    short_term_plr_freezes_in_silence();
    reset_request_is_applied_by_the_next_run();
    rescan_keeps_the_selected_preset_by_name();
    language_state_round_trips();
    output_parameters_have_output_hint();
    ranges_match_spec();
    values_follow_analysis_result();
    out_of_range_and_non_finite_values_are_bounded();
    silence_values_are_finite();
    score_is_minus1_without_preset();
    writes_to_outputs_are_ignored();
    TEST_SUMMARY();
    return 0;
}
