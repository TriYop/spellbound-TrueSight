#include "TrueSightPluginAdapter.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <audioplugins/common/hui/ZoomState.h>
#include "extra/ScopedDenormalDisable.hpp"

START_NAMESPACE_DISTRHO

namespace {
namespace ZoomState = audioplugins::common::hui::ZoomState;
constexpr const char* kPresetStateKey = "preset";
constexpr const char* kLangStateKey   = "lang";

// The six output parameters, in enum order from kParameterLufsM. def is the
// "nothing measured" value, also published instead of NaN/inf.
struct OutputSpec { const char* name; const char* symbol; const char* unit; float min, max, def; };
constexpr OutputSpec kOutputs[] = {
    { "Momentary Loudness",  "lufs_m",      "LUFS",  -70.f,  10.f,  -70.f },
    { "Short-term Loudness", "lufs_s",      "LUFS",  -70.f,  10.f,  -70.f },
    { "Integrated Loudness", "lufs_i",      "LUFS",  -70.f,  10.f,  -70.f },
    { "True Peak",           "true_peak",   "dBTP", -100.f,   6.f, -100.f },
    { "Correlation",         "correlation", "",       -1.f,   1.f,    1.f },
    { "Score",               "score",       "",       -1.f, 100.f,   -1.f },
};
static_assert(std::size(kOutputs) == kParameterCount - kParameterLufsM);

float bounded(const std::atomic<float>& value, const uint32_t index) noexcept
{
    const OutputSpec& spec = kOutputs[index - kParameterLufsM];
    const float v = value.load(std::memory_order_relaxed);
    return std::isfinite(v) ? std::clamp(v, spec.min, spec.max) : spec.def;
}
}

TrueSightPluginAdapter::TrueSightPluginAdapter()
    : Plugin(kParameterCount, 0, kStateCount)
    // The library is loaded first: the selection starts on its first preset.
    , selection_((presetManager_.reloadFromCurrentDirs(), presetManager_))
{
}

void TrueSightPluginAdapter::initState(const uint32_t index, State& state)
{
    switch (index)
    {
    case kStateZoom:
        state.key = ZoomState::kStateKey;
        state.label = "Zoom";
        state.defaultValue = "0";
        break;
    case kStatePreset:
        state.key = kPresetStateKey;
        state.label = "Reference preset";
        state.defaultValue = "";
        break;
    case kStateLang:
        state.key = kLangStateKey;
        state.label = "Language";
        state.defaultValue = "";
        break;
    }
}

String TrueSightPluginAdapter::getState(const char* key) const
{
    if (key == nullptr)
        return String();
    if (std::strcmp(key, ZoomState::kStateKey) == 0)
        return String(zoomState_.text().c_str());
    if (std::strcmp(key, kPresetStateKey) == 0)
        return String(selection_.name().c_str());
    if (std::strcmp(key, kLangStateKey) == 0)
        return String(kLanguages[language_.load(std::memory_order_relaxed)]);
    return String();
}

void TrueSightPluginAdapter::setState(const char* key, const char* value)
{
    if (key == nullptr)
        return;
    if (std::strcmp(key, ZoomState::kStateKey) == 0)
    {
        zoomState_.set(value);   // junk/null ignored
    }
    else if (std::strcmp(key, kPresetStateKey) == 0)
    {
        selection_.restore(value);
    }
    else if (std::strcmp(key, kLangStateKey) == 0 && value != nullptr)
    {
        for (int i = 0; i < static_cast<int>(std::size(kLanguages)); ++i)
            if (std::strcmp(value, kLanguages[i]) == 0)
                language_.store(i, std::memory_order_relaxed);
    }
}

void TrueSightPluginAdapter::initParameter(const uint32_t index, Parameter& parameter)
{
    if (index >= kParameterLufsM && index < kParameterCount)
    {
        const OutputSpec& spec = kOutputs[index - kParameterLufsM];
        parameter.hints  = kParameterIsOutput;
        parameter.name   = spec.name;
        parameter.symbol = spec.symbol;
        parameter.unit   = spec.unit;
        parameter.ranges.def = spec.def;
        parameter.ranges.min = spec.min;
        parameter.ranges.max = spec.max;
        return;
    }
    if (index != kParameterPresetIndex) return;
    parameter.hints  = kParameterIsAutomatable | kParameterIsInteger;
    parameter.name   = "Preset";
    parameter.symbol = "preset";
    parameter.ranges.def = 0.f;
    parameter.ranges.min = 0.f;
    parameter.ranges.max = static_cast<float>(kMaxPresetIndex);
}

float TrueSightPluginAdapter::getParameterValue(const uint32_t index) const
{
    const AnalysisResult& r = analyser_.result;
    switch (index)
    {
    case kParameterPresetIndex:
        // "No preset" has no parameter value of its own: report the range minimum.
        return static_cast<float>(std::max(0, selection_.index()));
    case kParameterLufsM:       return bounded(r.momentaryLufs, index);
    case kParameterLufsS:       return bounded(r.shortTermLufs, index);
    case kParameterLufsI:       return bounded(r.integratedLufs, index);
    case kParameterTruePeak:    return bounded(r.truePeakDbtp, index);
    case kParameterCorrelation: return bounded(r.overallCorrelation, index);
    case kParameterScore:
    {
        if (selection_.index() < 0)
            return -1.f;
        const float score = bounded(scoreOverall_, index);
        return score < 0.f ? -1.f : score;   // nothing between "none" and 0
    }
    default:                    return 0.f;
    }
}

void TrueSightPluginAdapter::setParameterValue(const uint32_t index, const float value)
{
    if (index == kParameterPresetIndex)
        selection_.setFromHost(value);
}

void TrueSightPluginAdapter::activate()
{
    analyser_.prepare(getSampleRate(), static_cast<int>(getBufferSize()), 2);
    analyser_.resetPeaks();
    wasPlaying_ = false;
    wasTransportPlaying_ = false;
}

void TrueSightPluginAdapter::deactivate()
{
    analyser_.suspend();
}

void TrueSightPluginAdapter::bufferSizeChanged(const uint32_t newBufferSize)
{
    analyser_.prepare(getSampleRate(), static_cast<int>(newBufferSize), 2);
    analyser_.resetPeaks();
}

void TrueSightPluginAdapter::sampleRateChanged(const double newSampleRate)
{
    analyser_.prepare(newSampleRate, static_cast<int>(getBufferSize()), 2);
    analyser_.resetPeaks();
}

void TrueSightPluginAdapter::run(const float** inputs, float** outputs, uint32_t frames)
{
    const ScopedDenormalDisable noDenormals;

    selection_.tick();

    if (outputs[0] != inputs[0]) std::memcpy(outputs[0], inputs[0], sizeof(float) * frames);
    if (outputs[1] != inputs[1]) std::memcpy(outputs[1], inputs[1], sizeof(float) * frames);

    // Manual reset from the UI.
    if (resetRequested_.exchange(false, std::memory_order_relaxed))
    {
        analyser_.resetPeaks();
        analyser_.resetIntegrated();
    }

    // Loudness and true peak restart when the host transport starts, and see
    // every block so momentary/short-term fall back during silence.
    const bool transportPlaying = getTimePosition().playing;
    if (transportPlaying && !wasTransportPlaying_)
        analyser_.resetIntegrated();
    wasTransportPlaying_ = transportPlaying;
    analyser_.processLoudness(outputs, 2, static_cast<int>(frames));

    // Band statistics are not tied to the transport (not every host has one):
    // gate on signal level exactly like TrueSight's pre-migration Standalone
    // path did (see pre-DPF PluginProcessor.cpp's "Standalone
    // (no playhead)" branch) -- simpler and format-uniform.
    double sumSq = 0.0;
    for (uint32_t i = 0; i < frames; ++i)
        sumSq += static_cast<double>(outputs[0][i]) * outputs[0][i];
    const float rms = static_cast<float>(std::sqrt(sumSq / std::max<uint32_t>(1, frames)));
    const bool shouldProcess = rms > 1e-4f;

    isPlaying_.store(shouldProcess, std::memory_order_relaxed);
    if (shouldProcess && !wasPlaying_)
        analyser_.resetPeaks();
    wasPlaying_ = shouldProcess;

    if (shouldProcess)
        analyser_.process(outputs, 2, static_cast<int>(frames));
}

Plugin* createPlugin() { return new TrueSightPluginAdapter(); }

END_NAMESPACE_DISTRHO
