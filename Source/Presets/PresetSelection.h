#pragma once
#include "PresetManager.h"
#include <algorithm>
#include <atomic>
#include <optional>
#include <string>

// After a rescan: the index to report to the host, if any. Only a real change
// to an existing preset ("no preset" has no parameter value of its own).
inline std::optional<int> presetIndexToNotify (int before, int after) noexcept
{
    return after != before && after >= 0 ? std::optional<int> (after) : std::nullopt;
}

// Which reference preset is selected. The selection is remembered by name (the
// "preset" plugin state); the automatable index parameter is only a view of it.
//
// A project restore delivers the name *and* the index saved next to it, and the
// library may have changed in between: the stale index must not replace the
// restored name. DPF applies the parameter right after the states (CLAP, VST3)
// or at the start of the first run() (LV2), so restore() arms a guard that drops
// that one index write and expires after two processed blocks.
//
// The index refers to the list the selection is bound to, not necessarily to the
// library's newest one: after a PresetManager::reload(), call resync() to
// re-resolve the selection by name. Until then name() is unaffected.
//
// index()/parameterValue()/setFromHost()/tick() are lock-free (audio thread safe);
// name()/restore()/resync()/view() allocate or lock and must stay off it.
class PresetSelection
{
public:
    // The library must already be loaded.
    explicit PresetSelection (const PresetManager& library)
        : library_ (library), bound_ (library.snapshot()),
          count_ (static_cast<int> (bound_->size())), index_ (bound_->empty() ? -1 : 0) {}

    // -1 = no preset.
    int index() const noexcept
    {
        const int last = count_.load (std::memory_order_relaxed) - 1;
        return std::min (index_.load (std::memory_order_relaxed), last);   // -1 when empty
    }

    // The index parameter's value: the host's last write as written (a host
    // reads back what it set, even when the library clamps the selection),
    // otherwise the selection, with "no preset" reported as 0 (range minimum).
    int parameterValue() const noexcept
    {
        const int requested = hostValue_.load (std::memory_order_relaxed);
        return requested >= 0 ? requested : std::max (0, index());
    }

    // Explicit user pick: always applies.
    void select (int i) noexcept
    {
        guardBlocks_.store (0, std::memory_order_relaxed);
        hostValue_.store (kFollowSelection, std::memory_order_relaxed);
        apply (i);
    }

    // Host parameter write (automation or restore). maxValue is the top of the
    // parameter range; the selection itself is clamped to the bound list.
    void setFromHost (float value, int maxValue = kMaxHostValue) noexcept
    {
        if (guardBlocks_.exchange (0, std::memory_order_relaxed) > 0)
            return;
        // Bound before the int conversions, which are undefined for huge values.
        const int requested = static_cast<int> (std::clamp (value + 0.5f, 0.f, static_cast<float> (maxValue)));
        hostValue_.store (requested, std::memory_order_relaxed);
        apply (std::min (requested, std::max (0, count_.load (std::memory_order_relaxed) - 1)));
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
        guardBlocks_.store (kGuardBlocks, std::memory_order_relaxed);
        const std::lock_guard<std::mutex> lock (mutex_);
        bind (name);
    }

    // Moves to the library's current list, keeping the selected preset by name.
    void resync()
    {
        const std::lock_guard<std::mutex> lock (mutex_);
        bind (nameLocked());
    }

    // The bound list and the index into it, read together: a UI showing the
    // list and the selection from one view() never mixes two library versions.
    struct View
    {
        std::shared_ptr<const PresetManager::PresetList> list;
        int index = -1;
    };
    View view() const
    {
        const std::lock_guard<std::mutex> lock (mutex_);
        return { bound_, index() };
    }

    // Name to persist. With no preset selected, the missing name is kept so
    // that reinstalling the preset brings it back.
    std::string name() const
    {
        const std::lock_guard<std::mutex> lock (mutex_);
        return nameLocked();
    }

private:
    static constexpr int kGuardBlocks = 2;
    static constexpr int kFollowSelection = -1;     // hostValue_: no pending host write
    static constexpr int kMaxHostValue = 1 << 20;   // keeps value + 0.5f exact

    void apply (int i) noexcept
    {
        const int count = count_.load (std::memory_order_relaxed);
        index_.store (count > 0 ? std::clamp (i, 0, count - 1) : -1, std::memory_order_relaxed);
    }

    std::string nameLocked() const
    {
        const int i = index();
        return i >= 0 && static_cast<size_t> (i) < bound_->size() ? (*bound_)[static_cast<size_t> (i)].name
                                                                  : remembered_;
    }

    // An empty name (nothing ever chosen) selects the first preset.
    void bind (std::string name)
    {
        hostValue_.store (kFollowSelection, std::memory_order_relaxed);
        bound_ = library_.snapshot();
        remembered_ = std::move (name);
        int found = remembered_.empty() && ! bound_->empty() ? 0 : -1;
        for (size_t i = 0; found < 0 && i < bound_->size(); ++i)
            if ((*bound_)[i].name == remembered_)
                found = static_cast<int> (i);
        count_.store (static_cast<int> (bound_->size()), std::memory_order_relaxed);
        index_.store (found, std::memory_order_relaxed);
    }

    const PresetManager& library_;
    mutable std::mutex mutex_;   // guards bound_ and remembered_
    std::shared_ptr<const PresetManager::PresetList> bound_;
    std::atomic<int> count_;     // bound_->size(), for the audio thread
    std::atomic<int> index_;
    std::atomic<int> guardBlocks_ { 0 };
    std::atomic<int> hostValue_ { kFollowSelection };
    std::string remembered_;
};
