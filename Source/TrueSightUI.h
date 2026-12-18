#pragma once
#include "DistrhoUI.hpp"
#include "TrueSightPluginAdapter.h"
#include "Analysis/BandConfig.h"
#include "Analysis/AdviceAdapter.h"
#include "UI/MasteringAdvicePanel.h"
#include "Analysis/AdvicePanelModel.h"
#include "audioplugins/common/hui/dgl/Button.h"
#include "audioplugins/common/hui/dgl/PillSelector.h"
#include "audioplugins/common/hui/dgl/SpectrumMeter.h"
#include "audioplugins/common/hui/dgl/CorrelationGauge.h"
#include "audioplugins/common/hui/dgl/PresetSelector.h"
#include "audioplugins/common/hui/dgl/AdviceLabel.h"
#include "audioplugins/common/hui/dgl/ZoomPills.h"
#include <array>
#include <memory>
#include <string>

START_NAMESPACE_DISTRHO

class TrueSightUI : public UI
{
public:
    TrueSightUI();
    // The plugin's score output reads -1 once no UI computes it.
    ~TrueSightUI() override;

protected:
    void parameterChanged(uint32_t index, float value) override;
    void uiIdle() override;
    void onNanoDisplay() override;
    void stateChanged(const char* key, const char* value) override;
    void uiFileBrowserSelected(const char* filename) override;

private:
    enum class Message { none, warmup, noPreset };

    // Mirrors the selection's bound list and index (one consistent view);
    // returns the selected preset in that list, or nullptr.
    const audioplugins::common::analysis::PresetData* syncPresetSelector();
    void showMessage(Message message, const AdvicePanelModel& model);
    void applyLanguage();
    void startExport();   // captures the markdown now, then opens the save dialog
    // A host-visible preset index change, wrapped in a begin/end edit gesture.
    void notifyHostPresetIndex(int index);

    TrueSightPluginAdapter* const fPluginPtr;

    std::unique_ptr<audioplugins::common::hui::dgl::SpectrumMeter> fSpectrumMeter;
    std::array<std::unique_ptr<audioplugins::common::hui::dgl::CorrelationGauge>, BandConfig::numBands> fCorrelationGauges;
    // Declared BEFORE fPresetSelector so an open preset dropdown draws over the pills.
    audioplugins::common::hui::dgl::ZoomPills fZoomPills;
    std::unique_ptr<audioplugins::common::hui::dgl::PresetSelector> fPresetSelector;
    std::unique_ptr<audioplugins::common::hui::dgl::Button> fRescanButton;
    std::unique_ptr<audioplugins::common::hui::dgl::Button> fResetButton;
    std::unique_ptr<audioplugins::common::hui::dgl::Button> fExportButton;
    std::string fPendingExport;   // markdown captured at click time, written on dialog accept
    std::unique_ptr<audioplugins::common::hui::dgl::PillSelector> fLanguagePills;   // FR, EN
    std::unique_ptr<audioplugins::common::hui::dgl::AdviceLabel> fWarmupLabel;
    std::unique_ptr<MasteringAdvicePanel> fAdvicePanel;
    std::shared_ptr<const PresetManager::PresetList> fPresetView;   // the selector's entries
    int fShownPresetIndex = -1;
    Message fShownMessage = Message::none;
    audioplugins::common::analysis::Language fShownMessageLanguage = audioplugins::common::analysis::Language::En;
    std::string fLanguageState;   // "lang" state: "fr", "en" or "" (follow the locale)
    audioplugins::common::analysis::Language fLanguage = audioplugins::common::analysis::Language::En;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrueSightUI)
};

END_NAMESPACE_DISTRHO
