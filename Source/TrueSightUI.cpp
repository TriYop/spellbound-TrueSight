#include "TrueSightUI.h"
#include "audioplugins/common/presets/PresetBrowser.h"   // for PresetEntry only

#include <algorithm>

START_NAMESPACE_DISTRHO

using audioplugins::common::hui::dgl::SpectrumMeter;
using audioplugins::common::hui::dgl::CorrelationGauge;
using audioplugins::common::hui::dgl::PresetSelector;
using audioplugins::common::hui::dgl::AdviceLabel;
using audioplugins::common::hui::dgl::AdviceCategory;
using audioplugins::common::presets::PresetEntry;

static constexpr uint kWindowWidth  = 760;
// Was 520, too short for fAdvicePanel below -- see fAdvicePanel's setSize() call
// in the constructor and I1 in the final whole-branch review: with up to
// AnalysisResult::maxResonances (8) resonance-cut rows starting at panel-local
// y=68 and stepping 12px each (MasteringAdvicePanel::onNanoDisplay()), the panel
// needs ~172px of height to show all of them without painting past its own
// bottom edge (DGL does not clip a NanoSubWidget to its bounds).
static constexpr uint kWindowHeight = 640;

// Carried over from the JUCE-era PluginEditor.cpp's kPercentileWarmupSec
// (pre-DPF PluginEditor.cpp:34) -- gates buildAnalysisSnapshot()'s
// use of the percentile (p50/p95) bands until this many seconds of playback
// have accumulated since the last resetPeaks().
static constexpr float kPercentileWarmupSec = 2.0f;

static constexpr const char* kWarmupText = "Play audio to compute mastering recommendations";

// Preset bar: selector at x=20 (closed 300x28), pills right-aligned to the
// content edge (kWindowWidth - 20) and clear of the selector by 8px.
static constexpr float kPresetBarX = 20.0f, kPresetBarY = 12.0f, kPresetBarH = 28.0f;
static constexpr float kPresetSelectorW = 300.0f;

TrueSightUI::TrueSightUI()
    : UI(kWindowWidth, kWindowHeight, true)
    , fPluginPtr(static_cast<TrueSightPluginAdapter*>(getPluginInstancePointer()))
    , fZoomPills(this, kWindowWidth, kWindowHeight,
                 audioplugins::common::hui::dgl::PillSelectorPalette{},   // hardware-theme defaults
                 [this](const char* key, const char* value) { setState(key, value); })
{
    // Registers DPF's built-in NANOVG_DEJAVU_SANS_TTF font with this UI's
    // NanoVG context. PresetSelector::onNanoDisplay() calls
    // fontFace(NANOVG_DEJAVU_SANS_TTF) internally (see Common's
    // src/hui/dgl/PresetSelector.cpp) -- without this call the font lookup
    // fails silently and preset names never render. Same idiom as Hex's
    // HexUI::HexUI(), which calls this first for the same reason.
    loadSharedResources();

    fSpectrumMeter = std::make_unique<SpectrumMeter>(this);
    fSpectrumMeter->setAbsolutePos(20, 60);
    fSpectrumMeter->setSize(720, 240);

    for (int i = 0; i < BandConfig::numBands; ++i)
    {
        fCorrelationGauges[static_cast<size_t>(i)] = std::make_unique<CorrelationGauge>(this);
        fCorrelationGauges[static_cast<size_t>(i)]->setAbsolutePos(20 + i * 100, 320);
        fCorrelationGauges[static_cast<size_t>(i)]->setSize(90, 70);
    }

    fPresetSelector = std::make_unique<PresetSelector>(this);
    fPresetSelector->setAbsolutePos(static_cast<int>(kPresetBarX), static_cast<int>(kPresetBarY));
    fPresetSelector->setClosedSize(static_cast<uint>(kPresetSelectorW), static_cast<uint>(kPresetBarH));
    fPresetSelector->onIndexSelected = [this](int index)
    {
        fPluginPtr->selectPreset(index);
        setParameterValue(kParameterPresetIndex, static_cast<float>(index));   // notify host
    };

    fWarmupLabel = std::make_unique<AdviceLabel>(this);
    fWarmupLabel->setAbsolutePos(20, 400);
    fWarmupLabel->setSize(720, 28);
    fWarmupLabel->setCategory(AdviceCategory::WARNING);
    fWarmupLabel->setText(kWarmupText);

    fAdvicePanel = std::make_unique<MasteringAdvicePanel>(this);
    fAdvicePanel->setAbsolutePos(20, 440);
    // 180px is enough to show the fixed header rows (per-band EQ, mixbus, LRA/
    // limiter -- ending around panel-local y=62) plus all
    // AnalysisResult::maxResonances (8) possible resonance-cut rows starting at
    // y=68 and stepping 12px, without the panel's own onNanoDisplay() painting
    // past its bottom edge. See kWindowHeight above (I1, final whole-branch review).
    fAdvicePanel->setSize(720, 180);

    fZoomPills.place(static_cast<float>(kWindowWidth) - kPresetBarX, kPresetBarY, kPresetBarH,
                     kPresetBarX + kPresetSelectorW + 8.0f);

    refreshPresetSelector();
}

void TrueSightUI::stateChanged(const char* key, const char* value)
{
    fZoomPills.onStateChanged(key, value);
}

void TrueSightUI::refreshPresetSelector()
{
    const auto presets = fPluginPtr->getPresetManager().snapshot();
    std::vector<PresetEntry> entries;
    entries.reserve(presets->size());
    for (const auto& preset : *presets)
        entries.push_back({ preset.name, /*isFactory=*/true });   // no user Save/Delete -- see plan's Deviation 3
    fPresetSelector->setEntries(std::move(entries));
    syncPresetSelector();
}

void TrueSightUI::syncPresetSelector()
{
    const int index = fPluginPtr->getSelectedPresetIndex();
    if (index != fShownPresetIndex)
    {
        fShownPresetIndex = index;
        fPresetSelector->setCurrentIndex(index);   // -1 shows "(no preset)"
    }
}

void TrueSightUI::parameterChanged(uint32_t, float)
{
    // The host value cannot express "no preset" and may be a stale restore
    // value; uiIdle() mirrors the plugin's actual selection instead.
}

void TrueSightUI::uiIdle()
{
    fZoomPills.onIdle();
    syncPresetSelector();

    const auto snap = fPluginPtr->getAnalysisResult().read();

    std::array<float, BandConfig::numBands> levelsL{}, levelsR{}, refs{};
    const auto presets = fPluginPtr->getPresetManager().snapshot();
    const auto* preset = fShownPresetIndex >= 0 && static_cast<size_t>(fShownPresetIndex) < presets->size()
                             ? &(*presets)[static_cast<size_t>(fShownPresetIndex)] : nullptr;

    for (int i = 0; i < BandConfig::numBands; ++i)
    {
        // Map dBFS (BandConfig::displayFloorDb..displayCeilDb) to 0..1 for the meter.
        const float floor = BandConfig::displayFloorDb, ceil = BandConfig::displayCeilDb;
        levelsL[static_cast<size_t>(i)] = std::clamp((snap.rmsDbL[static_cast<size_t>(i)] - floor) / (ceil - floor), 0.f, 1.f);
        levelsR[static_cast<size_t>(i)] = std::clamp((snap.rmsDbR[static_cast<size_t>(i)] - floor) / (ceil - floor), 0.f, 1.f);
        if (preset != nullptr)   // 0 = no reference line
            refs[static_cast<size_t>(i)] = std::clamp((preset->bandRmsDb[static_cast<size_t>(i)] - floor) / (ceil - floor), 0.f, 1.f);

        fCorrelationGauges[static_cast<size_t>(i)]->setValue(
            (snap.correlation[static_cast<size_t>(i)] + 1.f) * 0.5f);   // correlation is -1..1, gauge wants 0..1
    }
    fSpectrumMeter->setLevels(levelsL.data(), levelsR.data());
    fSpectrumMeter->setReferences(refs.data());

    const float overallMax = (snap.peakOverallDbL + snap.peakOverallDbR) * 0.5f;
    showMessage(preset == nullptr ? Message::noPreset
                : overallMax <= -99.f ? Message::warmup : Message::none);

    if (overallMax > -99.f)
    {
        fAdvicePanel->setVisible(true);
        auto resonances = buildResonancePeaks(snap);
        if (preset != nullptr)
        {
            const auto commonSnap = buildAnalysisSnapshot(snap, kPercentileWarmupSec);
            const auto advice = audioplugins::common::analysis::deriveAdvice(commonSnap, *preset);
            fAdvicePanel->update(advice, resonances, snap.lraLu);
        }
        else
        {
            fAdvicePanel->updateMeasurements(resonances, snap.lraLu);
        }
    }
    else
    {
        fAdvicePanel->setVisible(false);
    }
}

void TrueSightUI::showMessage(const Message message)
{
    if (message == fShownMessage) return;
    fShownMessage = message;

    if (message == Message::warmup)
        fWarmupLabel->setText(kWarmupText);
    else if (message == Message::noPreset)
        fWarmupLabel->setText("No reference preset. Presets folder: "
                              + audioplugins::common::analysis::currentDirs().userPresets().string());
    fWarmupLabel->setVisible(message != Message::none);
}

void TrueSightUI::onNanoDisplay() {}

UI* createUI() { return new TrueSightUI(); }

END_NAMESPACE_DISTRHO
