#pragma once
#include "PresetManager.h"
#include <algorithm>
#include <atomic>
#include <string>

// Which reference preset is selected. The selection is remembered by name (the
// "preset" plugin state); the automatable index parameter is only a view of it.
//
// A project restore delivers the name *and* the index saved next to it, and the
// library may have changed in between: the stale index must not replace the
// restored name. DPF applies the parameter right after the states (CLAP, VST3)
// or at the start of the first run() (LV2), so restore() arms a guard that drops
// that one index write and expires after two processed blocks.
//
// index()/setFromHost()/tick() are lock-free (audio thread safe);
// name()/restore() belong to the host's state thread.
class PresetSelection
{
public:
    // The library must already be loaded.
    explicit PresetSelection (const PresetManager& library)
        : library_ (library), index_ (library.getNumPresets() > 0 ? 0 : -1) {}

    // -1 = no preset.
    int index() const noexcept { return index_.load (std::memory_order_relaxed); }

    // Explicit user pick: always applies.
    void select (int i) noexcept
    {
        guardBlocks_.store (0, std::memory_order_relaxed);
        apply (i);
    }

    // Host parameter write (automation or restore).
    void setFromHost (float value) noexcept
    {
        if (guardBlocks_.exchange (0, std::memory_order_relaxed) > 0)
            return;
        // Bound before the int conversion, which is undefined for huge values.
        const float last = static_cast<float> (std::max (0, library_.getNumPresets() - 1));
        apply (static_cast<int> (std::clamp (value + 0.5f, 0.f, last)));
    }

    // Once per processed block.
    void tick() noexcept
    {
        int blocks = guardBlocks_.load (std::memory_order_relaxed);
        if (blocks > 0)
            guardBlocks_.compare_exchange_strong (blocks, blocks - 1, std::memory_order_relaxed);
    }

    // Empty/null = nothing was remembered: leave the selection to the index.
    void restore (const char* name)
    {
        if (name == nullptr || *name == '\0')
            return;
        remembered_ = name;
        guardBlocks_.store (kGuardBlocks, std::memory_order_relaxed);
        index_.store (library_.indexOfName (remembered_), std::memory_order_relaxed);
    }

    // Name to persist. With no preset selected, the missing name is kept so
    // that reinstalling the preset brings it back.
    std::string name() const
    {
        const int i = index();
        return i >= 0 ? library_.getPreset (i).name : remembered_;
    }

private:
    static constexpr int kGuardBlocks = 2;

    void apply (int i) noexcept
    {
        const int count = library_.getNumPresets();
        index_.store (count > 0 ? std::clamp (i, 0, count - 1) : -1, std::memory_order_relaxed);
    }

    const PresetManager& library_;
    std::atomic<int> index_;
    std::atomic<int> guardBlocks_ { 0 };
    std::string remembered_;
};
