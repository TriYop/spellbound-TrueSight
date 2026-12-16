#include "PresetManager.h"
#include <algorithm>

void PresetManager::reload (const audioplugins::common::analysis::SpellboundDirs& dirs)
{
    auto loaded = audioplugins::common::analysis::loadPresetLibrary (dirs);
    std::sort (loaded.begin(), loaded.end(),
               [] (const auto& a, const auto& b) { return a.name < b.name; });
    auto next = std::make_shared<const PresetList> (std::move (loaded));

    const std::lock_guard<std::mutex> lock (mutex_);
    count_.store (static_cast<int> (next->size()), std::memory_order_release);
    list_ = std::move (next);
}

void PresetManager::reloadFromCurrentDirs()
{
    reload (audioplugins::common::analysis::currentDirs());
}

std::shared_ptr<const PresetManager::PresetList> PresetManager::snapshot() const
{
    const std::lock_guard<std::mutex> lock (mutex_);
    return list_;
}

const audioplugins::common::analysis::PresetData& PresetManager::getPreset (int i) const
{
    return (*snapshot())[static_cast<size_t> (i)];
}

int PresetManager::indexOfName (const std::string& name) const
{
    const auto list = snapshot();
    for (size_t i = 0; i < list->size(); ++i)
        if ((*list)[i].name == name)
            return static_cast<int> (i);
    return -1;
}
