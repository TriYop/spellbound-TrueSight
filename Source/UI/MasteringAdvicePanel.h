#pragma once
#include "NanoVG.hpp"
#include "audioplugins/common/hui/Theme.h"
#include "audioplugins/common/analysis/AdviceSet.h"
#include "audioplugins/common/analysis/ResonancePeakPicker.h"
#include "Analysis/AdvicePanelModel.h"
#include <vector>

// NanoVG port of pre-DPF PluginEditor.cpp:551's
// drawAdvicePanel() (per the Task 8 plan's Deviation 4) -- a simplified,
// non-pixel-perfect numeric data table (per-band EQ gain/Q, mixbus comp,
// loudness/limiter target, resonance-cut list). Visual polish is deferred to
// Task 11's manual pass.
class MasteringAdvicePanel : public DGL_NAMESPACE::NanoSubWidget
{
public:
    explicit MasteringAdvicePanel(DGL_NAMESPACE::NanoTopLevelWidget* parent);

    void update(const audioplugins::common::analysis::AdviceSet& advice,
                const std::vector<audioplugins::common::analysis::ResonancePeak>& resonances,
                float lraLu);

    // No reference preset: measurements only, no advice against a target.
    void updateMeasurements(const std::vector<audioplugins::common::analysis::ResonancePeak>& resonances,
                            float lraLu);

    // Proximity section below the resonance rows: score, axes, status, advice
    // lines, all from the model (nothing is computed here).
    void setProximity(const AdvicePanelModel& model, const AdviceLabels& labels);

    // Panel-local y where the proximity section starts; the rows above it
    // (EQ, mixbus, LRA, up to 8 resonance cuts) end before it.
    static constexpr float kProximityTop = 172.f;
    // Height needed to show the proximity section in full.
    static constexpr float kFullHeight = kProximityTop + 128.f;

protected:
    void onNanoDisplay() override;

private:
    audioplugins::common::analysis::AdviceSet advice_;
    std::vector<audioplugins::common::analysis::ResonancePeak> resonances_;
    float lraLu_ = 0.f;
    bool hasAdvice_ = false;
    AdvicePanelModel proximity_;
    const AdviceLabels* labels_ = nullptr;

    void drawProximity(float w);

    DISTRHO_LEAK_DETECTOR(MasteringAdvicePanel)
};
