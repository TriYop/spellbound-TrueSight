#pragma once
#include "DistrhoPlugin.hpp"
#include "Analysis/AnalyserEngine.h"
#include "Presets/PresetManager.h"
#include "Presets/PresetSelection.h"
#include "audioplugins/common/hui/ZoomController.h"
#include <atomic>
#include <string>

START_NAMESPACE_DISTRHO

enum States { kStateZoom, kStatePreset, kStateLang, kStateCount };

// Fixed: parameter metadata is static (the LV2 ttl is generated at build time),
// so it must not depend on the size of the user's preset library. Values past
// the end of the library are clamped.
constexpr int kMaxPresetIndex = 1023;

class TrueSightPluginAdapter : public Plugin
{
public:
    TrueSightPluginAdapter();

protected:
    const char* getLabel() const override { return "TrueSight"; }
    const char* getDescription() const override { return "Realtime mix analyzer and pre-mastering advisor"; }
    const char* getMaker() const override { return "Spellbound"; }
    const char* getLicense() const override { return "https://spellbound.audio/plugins/truesight#license"; }
    uint32_t getVersion() const override { return d_version(0, 2, 0); }

    void initParameter(uint32_t index, Parameter& parameter) override;

    void initState(uint32_t index, State& state) override;
    String getState(const char* key) const override;
    void setState(const char* key, const char* value) override;

    void activate() override;
    void deactivate() override;
    void run(const float** inputs, float** outputs, uint32_t frames) override;

    // DPF's docs say these only fire while deactivated, but on LV2 specifically
    // lv2_set_options() calls setBufferSize(n, /*doCallback=*/true) at runtime
    // without a deactivate/activate cycle (DistrhoPluginLV2.cpp), and DPF's LV2
    // host-side prefers the host's nominalBlockLength over maxBlockLength when
    // both are offered. Without these overrides, analyser_'s scratch buffers
    // stay sized to whatever activate() saw, and a later run() with more frames
    // writes past them (heap-buffer-overflow, reproduced under ASAN). Re-prepare
    // on both callbacks so the DSP is always sized for the current buffer/rate,
    // regardless of which format or calling convention triggered the change.
    void bufferSizeChanged(uint32_t newBufferSize) override;
    void sampleRateChanged(double newSampleRate) override;

public:
    const AnalysisResult& getAnalysisResult() const noexcept { return analyser_.result; }
    const PresetManager& getPresetManager() const noexcept { return presetManager_; }
    // -1 = no preset (empty library, or the remembered preset is gone).
    int getSelectedPresetIndex() const noexcept { return selection_.index(); }
    // The selection's bound list with the index into it (see PresetSelection::view()).
    PresetSelection::View getPresetView() const { return selection_.view(); }
    // Re-reads the library (file I/O: UI thread only, never run()) and keeps
    // the selected preset by name; a vanished preset becomes "no preset".
    // Inline: the UI module does not link the DSP sources (see CMakeLists.txt).
    void rescanPresets()
    {
        presetManager_.reloadFromCurrentDirs();
        selection_.resync();
    }
    // Asks run() to reset peaks and integrated values on its next block. Lock-free.
    void requestReset() noexcept { resetRequested_.store(true, std::memory_order_relaxed); }
    // "fr", "en", or "" when never chosen (the UI then follows the locale).
    std::string getLanguageState() const { return kLanguages[language_.load(std::memory_order_relaxed)]; }
    // UI pick: unlike a host parameter write, never taken for a restore echo.
    void selectPreset(int index) noexcept { selection_.select(index); }
    // Published by the UI, which computes the score; -1 = none. It is the live
    // (3 s) score, not the stable one, and holds its last value during silence. The UI must
    // write -1 when it closes. Lock-free.
    void setScoreOverall(float score) noexcept { scoreOverall_.store(score, std::memory_order_relaxed); }
    bool isCurrentlyPlaying() const noexcept { return isPlaying_.load(std::memory_order_relaxed); }

    // Overrides Plugin's protected getParameterValue()/setParameterValue(),
    // re-declared public here (legal -- access control is per declaring
    // class, and a derived class may broaden it): TrueSightUI needs to read/
    // write the preset-index parameter directly through the
    // DISTRHO_PLUGIN_WANT_DIRECT_ACCESS pointer (see Common's PresetSelector
    // onIndexSelected handler in TrueSightUI.cpp), the same direct-access
    // idiom HexPluginAdapter's public getInputLevel()/getOutputLevel() use
    // for meters. Task 6's brief only documented the three accessors above as
    // its public surface; broadening these two is this task's fix for that
    // gap once TrueSightUI.cpp's actual call sites needed it.
    float getParameterValue(uint32_t index) const override;
    void setParameterValue(uint32_t index, float value) override;

private:
    static constexpr const char* kLanguages[] = { "", "fr", "en" };
    PresetManager presetManager_;
    PresetSelection selection_;   // must follow presetManager_
    std::atomic<int> language_ { 0 };   // index into kLanguages
    bool wasPlaying_ = false;                // signal gate
    bool wasTransportPlaying_ = false;       // host transport
    std::atomic<bool> isPlaying_ { false };
    AnalyserEngine analyser_;
    std::atomic<float> scoreOverall_ { -1.f };
    std::atomic<bool> resetRequested_ { false };
    // Lock-free: LV2 setState may run on the audio thread, getState on the main thread.
    audioplugins::common::hui::ZoomStateHolder zoomState_;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrueSightPluginAdapter)
};

END_NAMESPACE_DISTRHO
