#pragma once
#include "audioplugins/common/analysis/LoudnessAnalyser.h"

// Thin wrapper over AudioPluginsCommon's causal loudness implementation
// (LRA ported from this exact class — see Common/CLAUDE.md's common/analysis entry).
class LoudnessAnalyser
{
public:
    void prepare (double sampleRate) noexcept { impl_.prepare (sampleRate, 2); }
    void reset() noexcept { impl_.reset(); }
    void processBlock (const float* L, const float* R, int numSamples) noexcept
    {
        impl_.processBlock (L, R, numSamples);
    }
    float getLraLu() const noexcept { return impl_.getLraLu(); }
    float momentaryLufs() const noexcept { return impl_.momentaryLufs(); }
    float shortTermLufs() const noexcept { return impl_.shortTermLufs(); }
    float integratedLufs() const noexcept { return impl_.integratedLufs(); }
    float truePeakDbtp() const noexcept { return impl_.truePeakDbtp(); }

private:
    audioplugins::common::analysis::LoudnessAnalyser impl_;
};
