#include "Presets/PresetManager.h"
#include "preset_fixtures.h"
#include "test_runner.h"
#include <atomic>
#include <thread>

static void loads_from_user_dir()
{
    TempLibrary lib ("pm_user");
    TempLibrary::write (lib.dirs.userPresets(), "Zeta");
    TempLibrary::write (lib.dirs.userPresets(), "Alpha");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    CHECK (mgr.getNumPresets() == 2);
    CHECK_MSG (mgr.getPreset (0).name == "Alpha" && mgr.getPreset (1).name == "Zeta",
               "list should be sorted by name");
    CHECK (mgr.indexOfName ("Zeta") == 1);
}

static void user_overrides_system_by_name()
{
    TempLibrary lib ("pm_override");
    TempLibrary::write (lib.dirs.systemPresets(), "Same", "from system");
    TempLibrary::write (lib.dirs.userPresets(), "Same", "from user");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    CHECK (mgr.getNumPresets() == 1);
    CHECK (mgr.getPreset (0).description == "from user");
}

static void empty_library_has_zero_presets()
{
    TempLibrary lib ("pm_empty");   // no directory is ever created
    PresetManager mgr;
    mgr.reload (lib.dirs);
    CHECK (mgr.getNumPresets() == 0);
    CHECK (mgr.snapshot()->empty());
    CHECK_MSG (! std::filesystem::exists (lib.root), "loading must not create directories");
}

static void index_of_name_missing_is_minus1()
{
    TempLibrary lib ("pm_missing");
    TempLibrary::write (lib.dirs.userPresets(), "Here");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    CHECK (mgr.indexOfName ("Gone") == -1);
    CHECK (mgr.indexOfName ("") == -1);
}

static void legacy_dir_used_when_others_empty()
{
    TempLibrary lib ("pm_legacy");
    TempLibrary::write (lib.dirs.legacyPresets, "Old");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    CHECK (mgr.getNumPresets() == 1);
    CHECK (mgr.indexOfName ("Old") == 0);
}

static void reload_replaces_list_atomically()
{
    TempLibrary two ("pm_two"), three ("pm_three");
    for (const char* n : { "a2", "b2" })       TempLibrary::write (two.dirs.userPresets(), n);
    for (const char* n : { "a3", "b3", "c3" }) TempLibrary::write (three.dirs.userPresets(), n);

    PresetManager mgr;
    mgr.reload (two.dirs);
    const auto held = mgr.snapshot();

    std::atomic<bool> done { false };
    std::atomic<int> partial { 0 };
    std::thread reader ([&] {
        while (! done.load())
        {
            const auto list = mgr.snapshot();
            const bool isTwo   = list->size() == 2 && list->front().name == "a2" && list->back().name == "b2";
            const bool isThree = list->size() == 3 && list->front().name == "a3" && list->back().name == "c3";
            if (! isTwo && ! isThree)
                ++partial;
        }
    });
    for (int i = 0; i < 100; ++i)
        mgr.reload (i % 2 == 0 ? three.dirs : two.dirs);
    mgr.reload (three.dirs);
    done = true;
    reader.join();

    CHECK_MSG (partial.load() == 0, "reader saw a partial list");
    CHECK (mgr.getNumPresets() == 3);
    CHECK_MSG (held->size() == 2, "an old snapshot must stay valid and unchanged");
}

int main()
{
    loads_from_user_dir();
    user_overrides_system_by_name();
    empty_library_has_zero_presets();
    index_of_name_missing_is_minus1();
    legacy_dir_used_when_others_empty();
    reload_replaces_list_atomically();
    TEST_SUMMARY();
}
