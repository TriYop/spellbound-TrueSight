#pragma once
// Live (3 s) meters for the proximity score. Header-only, allocation-free,
// lock-free: safe in run().
#include "audioplugins/common/analysis/StereoWidth.h"
#include "audioplugins/common/analysis/TruePeak.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

// Stereo width = 10*log10(E_side / E_mid) like Common's
// StereoWidthAccumulator (same clamps and floors), but on exponentially
// weighted energies so it follows the last few seconds instead of the whole
// take. alpha is the per-block decay, exp(-n / (tau * fs)).
class ShortTermWidth
{
public:
    using Accumulator = audioplugins::common::analysis::StereoWidthAccumulator;

    void reset() noexcept { mid_ = side_ = 0.0; seen_ = false; }

    void addBlock (const float* L, const float* R, int n, double alpha) noexcept
    {
        double mid2 = 0.0, side2 = 0.0;
        int count = 0;
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) continue;
            const double m = 0.5 * (double (L[i]) + double (R[i]));
            const double s = 0.5 * (double (L[i]) - double (R[i]));
            mid2 += m * m;
            side2 += s * s;
            ++count;
        }
        if (count == 0) return;
        mid_  = alpha * mid_  + (1.0 - alpha) * (mid2 / count);
        side_ = alpha * side_ + (1.0 - alpha) * (side2 / count);
        seen_ = true;
    }

    std::optional<float> widthDb() const noexcept
    {
        if (! seen_ || mid_ + side_ < Accumulator::kMidFloor) return std::nullopt;
        const double ratio = side_ / std::max (mid_, Accumulator::kMidFloor);
        if (ratio <= 0.0) return Accumulator::kMinDb;
        const double db = 10.0 * std::log10 (ratio);
        return static_cast<float> (std::clamp (db, double (Accumulator::kMinDb), double (Accumulator::kMaxDb)));
    }

private:
    double mid_ = 0.0, side_ = 0.0;
    bool seen_ = false;
};

// True-peak hold over the last 3 s: per 100 ms bucket, the maximum
// BS.1770-4 Annex 2 true peak; hold = max of the last kBuckets full buckets
// plus the current one (3.0-3.1 s).
//
// The 4x interpolator is a local copy of Common's TruePeak (same table, same
// tap alignment) because TruePeak can only reset its peak together with its
// filter history, and restarting the filter from zeros at every bucket makes
// its output ring (measured: +1 dB on a sine). A peak-only reset in Common
// would let this class reuse TruePeak instead.
class ShortTermTruePeak
{
public:
    static constexpr int kBuckets = 30;
    static constexpr double kBucketSeconds = 0.1;
    static constexpr float kFloorDb = -100.f;   // = TruePeak::kFloorDb

    void prepare (double sampleRate) noexcept
    {
        bucketLength_ = std::max (1, static_cast<int> (std::lround (sampleRate * kBucketSeconds)));
        reset();
    }

    void reset() noexcept
    {
        for (auto& h : history_) h.fill (0.f);
        ring_.fill (0.f);
        bucketPeak_ = 0.f;
        pos_ = 0;
        filled_ = 0;
    }

    void process (const float* L, const float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            bucketPeak_ = std::max ({ bucketPeak_, push (0, L[i]), push (1, R[i]) });
            if (++filled_ == bucketLength_)
            {
                ring_[static_cast<size_t> (pos_)] = bucketPeak_;
                pos_ = (pos_ + 1) % kBuckets;
                bucketPeak_ = 0.f;
                filled_ = 0;
            }
        }
    }

    float peakDbtp() const noexcept
    {
        float peak = bucketPeak_;
        for (float v : ring_) peak = std::max (peak, v);
        if (! (peak > 1e-5f)) return kFloorDb;
        return std::max (kFloorDb, 20.f * std::log10 (peak));
    }

private:
    static constexpr int kTaps = audioplugins::common::analysis::TruePeak::kTapsPerPhase;
    // BS.1770-4 Annex 2, Table 1, phases 0 and 1 (2 and 3 mirror them).
    static constexpr float kPhase0[kTaps] = {
         0.0017089843750f,  0.0109863281250f, -0.0196533203125f,  0.0332031250000f,
        -0.0594482421875f,  0.1373291015625f,  0.9721679687500f, -0.1022949218750f,
         0.0476074218750f, -0.0266113281250f,  0.0148925781250f, -0.0083007812500f };
    static constexpr float kPhase1[kTaps] = {
        -0.0291748046875f,  0.0292968750000f, -0.0517578125000f,  0.0891113281250f,
        -0.1665039062500f,  0.4650878906250f,  0.7797851562500f, -0.2003173828125f,
         0.1015625000000f, -0.0582275390625f,  0.0330810546875f, -0.0189208984375f };

    // Shifts x into channel ch's history (h[0] newest) and returns the largest
    // absolute value of the four interpolated outputs.
    float push (int ch, float x) noexcept
    {
        auto& h = history_[static_cast<size_t> (ch)];
        for (int k = kTaps - 1; k > 0; --k) h[static_cast<size_t> (k)] = h[static_cast<size_t> (k - 1)];
        h[0] = std::isfinite (x) ? x : 0.f;
        float a0 = 0.f, a1 = 0.f, a2 = 0.f, a3 = 0.f;
        for (int k = 0; k < kTaps; ++k)
        {
            const float s = h[static_cast<size_t> (kTaps - 1 - k)];
            a0 += kPhase0[k] * s;
            a1 += kPhase1[k] * s;
            a2 += kPhase1[kTaps - 1 - k] * s;
            a3 += kPhase0[kTaps - 1 - k] * s;
        }
        return std::max ({ std::fabs (a0), std::fabs (a1), std::fabs (a2), std::fabs (a3) });
    }

    std::array<std::array<float, kTaps>, 2> history_ {};
    std::array<float, kBuckets> ring_ {};   // linear bucket peaks
    float bucketPeak_ = 0.f;
    int bucketLength_ = 4800;
    int pos_ = 0;
    int filled_ = 0;
};
