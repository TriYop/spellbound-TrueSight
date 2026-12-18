#include "TrueSightUI.h"
#include "Analysis/AdviceExport.h"
#include "audioplugins/common/presets/PresetBrowser.h"   // for PresetEntry only

#include <algorithm>
#include <cstdlib>
#include <cstring>

START_NAMESPACE_DISTRHO

using audioplugins::common::hui::dgl::SpectrumMeter;
using audioplugins::common::hui::dgl::CorrelationGauge;
using audioplugins::common::hui::dgl::PresetSelector;
using audioplugins::common::hui::dgl::AdviceLabel;
using audioplugins::common::hui::dgl::AdviceCategory;
using audioplugins::common::hui::dgl::Button;
using audioplugins::common::hui::dgl::PillSelector;
using audioplugins::common::analysis::Language;
using audioplugins::common::presets::PresetEntry;

static constexpr uint kWindowWidth  = 760;
// Was 520, too short for fAdvicePanel below -- see fAdvicePanel's setSize() call
// in the constructor and I1 in the final whole-branch review: with up to
// AnalysisResult::maxResonances (8) resonance-cut rows starting at panel-local
// y=68 and stepping 12px each (MasteringAdvicePanel::onNanoDisplay()), the panel
// needs ~172px of height to show all of them without painting past its own
// bottom edge (DGL does not clip a NanoSubWidget to its bounds). Raised to 760
// for the proximity section (score, axes, status, 6 advice lines) under them.
static constexpr uint kWindowHeight = 760;

// Carried over from the JUCE-era PluginEditor.cpp's kPercentileWarmupSec
// (pre-DPF PluginEditor.cpp:34) -- gates buildAnalysisSnapshot()'s
// use of the percentile (p50/p95) bands until this many seconds of playback
// have accumulated since the last resetPeaks().
static constexpr float kPercentileWarmupSec = 2.0f;

// Preset bar, left to right with 8px gaps: selector (closed 188x28), Rescan,
// Reset, Export, FR/EN pills (the selector was 260 before Export was added: the
// 160px zoom strip needs minX <= 580 inside the fixed 760px window); zoom pills right-aligned to the content edge
// (kWindowWidth - 20), clear of the language pills by 8px.
static constexpr float kPresetBarX = 20.0f, kPresetBarY = 12.0f, kPresetBarH = 28.0f;
static constexpr float kPresetSelectorW = 188.0f;
static constexpr float kGap = 8.0f;
static constexpr float kRescanX = kPresetBarX + kPresetSelectorW + kGap, kRescanW = 84.0f;
static constexpr float kResetX = kRescanX + kRescanW + kGap, kResetW = 100.0f;
static constexpr float kExportX = kResetX + kResetW + kGap, kExportW = 84.0f;
static constexpr float kLanguageX = kExportX + kExportW + kGap, kLanguageW = 64.0f;
static constexpr float kBarContentEnd = kLanguageX + kLanguageW;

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
    // index is into the selector's entries, which are the selection's bound list.
    fPresetSelector->onIndexSelected = [this](int index)
    {
        fPluginPtr->selectPreset(index);
        notifyHostPresetIndex(index);
    };

    fRescanButton = std::make_unique<Button>(this);
    fRescanButton->setAbsolutePos(static_cast<int>(kRescanX), static_cast<int>(kPresetBarY));
    fRescanButton->setSize(static_cast<uint>(kRescanW), static_cast<uint>(kPresetBarH));
    fRescanButton->onClick = [this]
    {
        const int before = fPluginPtr->getSelectedPresetIndex();
        fPluginPtr->rescanPresets();   // keeps the selection by name
        syncPresetSelector();
        // The same preset may now sit at another index: keep the host's value in step.
        if (const auto index = presetIndexToNotify(before, fPluginPtr->getSelectedPresetIndex()))
            notifyHostPresetIndex(*index);
    };

    fResetButton = std::make_unique<Button>(this);
    fResetButton->setAbsolutePos(static_cast<int>(kResetX), static_cast<int>(kPresetBarY));
    fResetButton->setSize(static_cast<uint>(kResetW), static_cast<uint>(kPresetBarH));
    fResetButton->onClick = [this] { fPluginPtr->requestReset(); };   // applied by run()

    fExportButton = std::make_unique<Button>(this);
    fExportButton->setAbsolutePos(static_cast<int>(kExportX), static_cast<int>(kPresetBarY));
    fExportButton->setSize(static_cast<uint>(kExportW), static_cast<uint>(kPresetBarH));
    fExportButton->setEnabled(false);   // uiIdle() enables it once there is signal and a preset
    fExportButton->onClick = [this] { startExport(); };

    fLanguagePills = std::make_unique<PillSelector>(this, 2);
    fLanguagePills->setAbsolutePos(static_cast<int>(kLanguageX), static_cast<int>(kPresetBarY));
    fLanguagePills->setSize(static_cast<uint>(kLanguageW), static_cast<uint>(kPresetBarH));
    fLanguagePills->setLabels({ "FR", "EN" });
    fLanguagePills->onSelected = [this](int index)
    {
        fLanguageState = languageStateValue(index == 0 ? Language::Fr : Language::En);
        setState("lang", fLanguageState.c_str());   // persisted by the plugin
        applyLanguage();
    };

    fWarmupLabel = std::make_unique<AdviceLabel>(this);
    fWarmupLabel->setAbsolutePos(20, 400);
    fWarmupLabel->setSize(720, 28);
    fWarmupLabel->setCategory(AdviceCategory::WARNING);
    fWarmupLabel->setVisible(false);   // showMessage() fills it on the first idle

    fAdvicePanel = std::make_unique<MasteringAdvicePanel>(this);
    fAdvicePanel->setAbsolutePos(20, 440);
    // 180px is enough to show the fixed header rows (per-band EQ, mixbus, LRA/
    // limiter -- ending around panel-local y=62) plus all
    // AnalysisResult::maxResonances (8) possible resonance-cut rows starting at
    // y=68 and stepping 12px, without the panel's own onNanoDisplay() painting
    // past its bottom edge. See kWindowHeight above (I1, final whole-branch review).
    // Below them, the proximity section (MasteringAdvicePanel::kFullHeight).
    fAdvicePanel->setSize(720, static_cast<uint>(MasteringAdvicePanel::kFullHeight));

    fZoomPills.place(static_cast<float>(kWindowWidth) - kPresetBarX, kPresetBarY, kPresetBarH,
                     kBarContentEnd + kGap);

    fLanguageState = fPluginPtr->getLanguageState();
    applyLanguage();
    syncPresetSelector();
}

TrueSightUI::~TrueSightUI()
{
    fPluginPtr->setScoreOverall(-1.f);
}

void TrueSightUI::stateChanged(const char* key, const char* value)
{
    fZoomPills.onStateChanged(key, value);
    if (key != nullptr && std::strcmp(key, "lang") == 0)
    {
        fLanguageState = value != nullptr ? value : "";
        applyLanguage();
    }
}

void TrueSightUI::notifyHostPresetIndex(const int index)
{
    editParameter(kParameterPresetIndex, true);
    setParameterValue(kParameterPresetIndex, static_cast<float>(index));
    editParameter(kParameterPresetIndex, false);
}

void TrueSightUI::applyLanguage()
{
    fLanguage = languageFromState(fLanguageState.c_str(), systemLocaleName());
    fLanguagePills->setSelected(fLanguage == Language::Fr ? 0 : 1);
    const AdviceLabels& labels = adviceLabels(fLanguage);
    fRescanButton->setLabel(labels.rescan);
    fResetButton->setLabel(labels.reset);
    fExportButton->setLabel(labels.exportAdvice);
}

void TrueSightUI::startExport()
{
    const auto* preset = syncPresetSelector();   // keeps fPresetView alive for this call
    const auto snap = fPluginPtr->getAnalysisResult().read();
    if (preset == nullptr || !canExportAdvice(snap, preset))
        return;
    std::string markdown = buildAdviceMarkdown(snap, *preset, kPercentileWarmupSec);
    if (markdown.empty())
        return;
    fPendingExport = std::move(markdown);

    const std::string startDir = adviceExportStartDir(std::getenv("HOME"), std::getenv("USERPROFILE"));
    const std::string defaultName = adviceExportFileName(preset->name);
    FileBrowserOptions options;
    options.saving = true;
    options.defaultName = defaultName.c_str();
    options.title = fLanguage == Language::Fr ? "Enregistrer les conseils de mastering"
                                              : "Save Mastering Advice";
    options.startDir = startDir.c_str();
    openFileBrowser(options);
}

void TrueSightUI::uiFileBrowserSelected(const char* filename)
{
    if (filename == nullptr)   // cancelled
    {
        fPendingExport.clear();
        return;
    }
    if (! writeAdviceExport(filename, fPendingExport))
        d_stderr("TrueSight: could not write the advice export to %s", filename);
    fPendingExport.clear();
}

const audioplugins::common::analysis::PresetData* TrueSightUI::syncPresetSelector()
{
    const PresetSelection::View view = fPluginPtr->getPresetView();
    if (view.list != fPresetView)
    {
        fPresetView = view.list;
        std::vector<PresetEntry> entries;
        entries.reserve(fPresetView->size());
        for (const auto& preset : *fPresetView)
            entries.push_back({ preset.name, /*isFactory=*/true });   // no user Save/Delete -- see plan's Deviation 3
        fPresetSelector->setEntries(std::move(entries));
        fShownPresetIndex = -2;   // force the index below
    }
    if (view.index != fShownPresetIndex)
    {
        fShownPresetIndex = view.index;
        fPresetSelector->setCurrentIndex(view.index);   // -1 shows "(no preset)"
    }
    return view.index >= 0 && static_cast<size_t>(view.index) < fPresetView->size()
               ? &(*fPresetView)[static_cast<size_t>(view.index)] : nullptr;
}

void TrueSightUI::parameterChanged(uint32_t, float)
{
    // The host value cannot express "no preset" and may be a stale restore
    // value; uiIdle() mirrors the plugin's actual selection instead.
}

void TrueSightUI::uiIdle()
{
    fZoomPills.onIdle();
    // fPresetView keeps the list alive while `preset` is used below.
    const auto* preset = syncPresetSelector();

    const auto snap = fPluginPtr->getAnalysisResult().read();
    // Only on a change: Button::setEnabled() cancels a press in progress, so
    // calling it every idle tick would drop most clicks.
    const bool canExport = canExportAdvice(snap, preset);
    if (fExportButton->isEnabled() != canExport)
        fExportButton->setEnabled(canExport);

    std::array<float, BandConfig::numBands> levelsL{}, levelsR{}, refs{};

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

    // Score, axes, advice lines and status: all computed by the model. The score
    // output publishes the live (3 s) score, which holds during silence.
    const AdvicePanelModel model = buildAdvicePanelModel(snap, preset, fLanguage);
    fPluginPtr->setScoreOverall(model.score.value_or(-1.f));
    fAdvicePanel->setProximity(model, adviceLabels(fLanguage));

    const float overallMax = (snap.peakOverallDbL + snap.peakOverallDbR) * 0.5f;
    showMessage(preset == nullptr ? Message::noPreset
                : overallMax <= -99.f ? Message::warmup : Message::none, model);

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

void TrueSightUI::showMessage(const Message message, const AdvicePanelModel& model)
{
    if (message == fShownMessage && fLanguage == fShownMessageLanguage) return;
    fShownMessage = message;
    fShownMessageLanguage = fLanguage;

    const AdviceLabels& labels = adviceLabels(fLanguage);
    if (message == Message::warmup)
        fWarmupLabel->setText(labels.warmup);
    else if (message == Message::noPreset)
        fWarmupLabel->setText(model.status + ". " + labels.presetsFolder
                              + audioplugins::common::analysis::currentDirs().userPresets().string());
    fWarmupLabel->setVisible(message != Message::none);
}

void TrueSightUI::onNanoDisplay() {}

UI* createUI() { return new TrueSightUI(); }

END_NAMESPACE_DISTRHO
