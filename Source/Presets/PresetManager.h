#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "audioplugins/common/analysis/PresetData.h"
#include "audioplugins/common/analysis/SpellboundPaths.h"

// Reference preset library read from disk (nothing is embedded), through
// Common's loadPresetLibrary(): user dir, then system dir, then the read-only
// legacy ~/.config/MixAdvice/Presets; the user's copy wins on a duplicate name.
// Sorted by name.
//
// reload() does file I/O: never call it from the audio thread. It builds a
// complete list and swaps it in, so a reader never sees a partial one.
// getNumPresets() is lock-free and safe on the audio thread.
class PresetManager
{
public:
    using PresetList = std::vector<audioplugins::common::analysis::PresetData>;

    void reload (const audioplugins::common::analysis::SpellboundDirs& dirs);
    void reloadFromCurrentDirs();

    int getNumPresets() const noexcept { return count_.load (std::memory_order_acquire); }

    // i must be in range; the reference is valid until the next reload().
    // Readers that can overlap a reload() must hold a snapshot() instead.
    const audioplugins::common::analysis::PresetData& getPreset (int i) const;

    std::shared_ptr<const PresetList> snapshot() const;

    // -1 if absent.
    int indexOfName (const std::string& name) const;

private:
    mutable std::mutex mutex_;   // guards list_ only
    std::shared_ptr<const PresetList> list_ = std::make_shared<const PresetList>();
    std::atomic<int> count_ { 0 };
};
