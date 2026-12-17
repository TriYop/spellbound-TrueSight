#include "Presets/PresetSelection.h"
#include "preset_fixtures.h"
#include "test_runner.h"

namespace {
struct Fixture
{
    TempLibrary lib;
    PresetManager mgr;
    explicit Fixture (const char* id) : lib (id)
    {
        for (const char* n : { "Alpha", "Bravo", "Charlie" })
            TempLibrary::write (lib.dirs.userPresets(), n);
        mgr.reload (lib.dirs);
    }
};
}

static void fresh_selection_is_first_preset()
{
    Fixture f ("sel_fresh");
    PresetSelection sel (f.mgr);
    CHECK (sel.index() == 0);
    CHECK (sel.name() == "Alpha");
}

static void host_index_is_clamped_to_list()
{
    Fixture f ("sel_clamp");
    PresetSelection sel (f.mgr);
    sel.setFromHost (999.f);
    CHECK (sel.index() == 2);
    sel.setFromHost (-4.f);
    CHECK (sel.index() == 0);
    sel.setFromHost (1.f);
    CHECK (sel.name() == "Bravo");
}

static void restored_name_wins_over_restored_index()
{
    Fixture f ("sel_wins");
    PresetSelection sel (f.mgr);
    sel.restore ("Charlie");
    sel.setFromHost (0.f);          // the stale index saved next to the name
    CHECK (sel.index() == 2);
    sel.setFromHost (1.f);          // later automation applies again
    CHECK (sel.index() == 1);
}

static void removed_preset_means_no_preset()
{
    Fixture f ("sel_removed");
    PresetSelection sel (f.mgr);
    sel.restore ("Deleted");
    sel.setFromHost (1.f);
    CHECK (sel.index() == -1);
    CHECK_MSG (sel.name() == "Deleted", "a re-save must keep the remembered name");
}

static void index_restored_after_first_block_is_still_ignored()
{
    // LV2 applies the control port at the start of the first run().
    Fixture f ("sel_lv2");
    PresetSelection sel (f.mgr);
    sel.restore ("Charlie");
    sel.tick();
    sel.setFromHost (0.f);
    CHECK (sel.index() == 2);
}

static void guard_expires_when_no_index_follows()
{
    Fixture f ("sel_expire");
    PresetSelection sel (f.mgr);
    sel.restore ("Charlie");
    sel.tick();
    sel.tick();
    sel.setFromHost (0.f);
    CHECK (sel.index() == 0);
}

static void user_pick_is_never_ignored()
{
    Fixture f ("sel_pick");
    PresetSelection sel (f.mgr);
    sel.restore ("Deleted");
    sel.select (1);
    CHECK (sel.name() == "Bravo");
    sel.setFromHost (2.f);
    CHECK (sel.index() == 2);
}

static void empty_saved_name_keeps_index_restore()
{
    Fixture f ("sel_noname");
    PresetSelection sel (f.mgr);
    sel.restore ("");
    sel.restore (nullptr);
    sel.setFromHost (2.f);
    CHECK (sel.index() == 2);
}

static void empty_library_is_safe()
{
    TempLibrary lib ("sel_empty");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    PresetSelection sel (mgr);
    CHECK (sel.index() == -1);
    CHECK (sel.name().empty());
    sel.setFromHost (3.f);
    sel.select (0);
    CHECK (sel.index() == -1);
    sel.restore ("Kept");
    CHECK (sel.name() == "Kept");
}

static void shrunk_library_is_safe_before_resync()
{
    Fixture f ("sel_shrink"), small ("sel_shrink_small");
    std::filesystem::remove (small.lib.dirs.userPresets() / "Bravo.xml");
    std::filesystem::remove (small.lib.dirs.userPresets() / "Charlie.xml");
    PresetSelection sel (f.mgr);
    sel.select (2);
    f.mgr.reload (small.lib.dirs);
    CHECK (sel.index() >= -1 && sel.index() <= 2);
    CHECK_MSG (sel.name() == "Charlie", "the name must not change just because the list did");
}

static void resync_follows_the_name_not_the_index()
{
    Fixture f ("sel_resync");
    PresetSelection sel (f.mgr);
    sel.select (1);                                   // Bravo
    std::filesystem::remove (f.lib.dirs.userPresets() / "Alpha.xml");
    f.mgr.reload (f.lib.dirs);
    sel.resync();
    CHECK (sel.index() == 0);
    CHECK (sel.name() == "Bravo");
    sel.setFromHost (999.f);                          // clamps to the new list
    CHECK (sel.index() == 1);
}

static void resync_never_switches_a_removed_preset()
{
    Fixture f ("sel_resync_removed");
    PresetSelection sel (f.mgr);
    sel.select (2);                                   // Charlie
    std::filesystem::remove (f.lib.dirs.userPresets() / "Charlie.xml");
    f.mgr.reload (f.lib.dirs);
    sel.resync();
    CHECK (sel.index() == -1);
    CHECK (sel.name() == "Charlie");
    TempLibrary::write (f.lib.dirs.userPresets(), "Charlie");
    f.mgr.reload (f.lib.dirs);
    sel.resync();
    CHECK (sel.index() == 2);
}

static void resync_selects_first_preset_when_none_was_ever_chosen()
{
    TempLibrary lib ("sel_resync_fresh");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    PresetSelection sel (mgr);
    TempLibrary::write (lib.dirs.userPresets(), "Alpha");
    mgr.reload (lib.dirs);
    sel.resync();
    CHECK (sel.index() == 0);
    CHECK (sel.name() == "Alpha");
}

static void view_pairs_the_index_with_the_bound_list()
{
    Fixture f ("sel_view");
    PresetSelection sel (f.mgr);
    sel.select (2);                                   // Charlie
    auto v = sel.view();
    CHECK (v.list && v.list->size() == 3);
    CHECK (v.index == 2 && (*v.list)[2].name == "Charlie");

    std::filesystem::remove (f.lib.dirs.userPresets() / "Alpha.xml");
    f.mgr.reload (f.lib.dirs);
    v = sel.view();
    CHECK_MSG (v.list && v.list->size() == 3, "until resync() the view keeps the bound list");
    CHECK (v.index == 2 && (*v.list)[2].name == "Charlie");

    sel.resync();
    v = sel.view();
    CHECK (v.list && v.list->size() == 2);
    CHECK (v.index == 1 && (*v.list)[1].name == "Charlie");
}

static void host_is_told_only_about_a_real_index_change()
{
    CHECK (! presetIndexToNotify (2, 2));
    CHECK (! presetIndexToNotify (2, -1));    // "no preset" has no parameter value
    CHECK (presetIndexToNotify (2, 1) == 1);
    CHECK (presetIndexToNotify (-1, 0) == 0);
}

// CLAP hosts (and clap-validator's param-set-events) read back the value they
// wrote: the parameter echoes the host's request even when the library clamps
// the selection, and follows the selection again after any other change.
static void parameter_echoes_the_host_request()
{
    TempLibrary lib ("sel_param_empty");
    PresetManager mgr;
    mgr.reload (lib.dirs);
    PresetSelection empty (mgr);
    CHECK (empty.parameterValue() == 0);              // the range minimum
    empty.setFromHost (517.f);
    CHECK (empty.index() == -1);
    CHECK (empty.parameterValue() == 517);

    Fixture f ("sel_param");
    PresetSelection sel (f.mgr);
    CHECK (sel.parameterValue() == 0);
    sel.setFromHost (999.f);
    CHECK (sel.index() == 2);
    CHECK (sel.parameterValue() == 999);
    sel.setFromHost (-4.f);
    CHECK (sel.parameterValue() == 0);
    sel.select (1);
    CHECK_MSG (sel.parameterValue() == 1, "a UI pick replaces the host request");
    sel.setFromHost (7.f);
    sel.restore ("Charlie");
    CHECK_MSG (sel.parameterValue() == 2, "a restored name replaces the host request");
    sel.setFromHost (0.f);                            // stale index, dropped
    CHECK (sel.parameterValue() == 2);
    sel.setFromHost (9.f);
    sel.resync();
    CHECK_MSG (sel.parameterValue() == 2, "a resync reports the re-resolved selection");
}

int main()
{
    parameter_echoes_the_host_request();
    host_is_told_only_about_a_real_index_change();
    view_pairs_the_index_with_the_bound_list();
    shrunk_library_is_safe_before_resync();
    resync_follows_the_name_not_the_index();
    resync_never_switches_a_removed_preset();
    resync_selects_first_preset_when_none_was_ever_chosen();
    fresh_selection_is_first_preset();
    host_index_is_clamped_to_list();
    restored_name_wins_over_restored_index();
    removed_preset_means_no_preset();
    index_restored_after_first_block_is_still_ignored();
    guard_expires_when_no_index_follows();
    user_pick_is_never_ignored();
    empty_saved_name_keeps_index_restore();
    empty_library_is_safe();
    TEST_SUMMARY();
}
