// The plugin's settings (src/plugin/config.h), read from a file beside this program as they are from the one beside the DLL.
#include "testing.h"

#include <windows.h>

#include <fstream>

#include "plugin/config.h"

namespace {

// The settings as they are after reading a TradeView.ini with those lines in it.
tv::Config Read(const std::string& lines)
{
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, file, MAX_PATH);
    wchar_t* const dot = wcsrchr(file, L'.');
    CHECK(dot != nullptr && wcslen(dot) == 4);
    wcscpy_s(dot, 5, L".ini");
    std::ofstream(file) << "[TradeView]\n" << lines;
    tv::g_cfg = tv::Config();
    tv::LoadConfig(nullptr);
    CHECK(tv::g_cfg.iniFound);
    DeleteFileW(file);
    const tv::Config read = tv::g_cfg;
    tv::g_cfg = tv::Config();
    return read;
}

}  // namespace

// wcstod reads "nan", and that is neither too small nor too large.
TEST(config_a_number_that_is_none_leaves_the_setting_as_it_was)
{
    const tv::Config usual;
    CHECK_EQ(Read("ui_scale = 1.5\nmouse_speed = 2\nsound_volume = 0.25").uiScale, 1.5f);
    CHECK_EQ(Read("sound_volume = 0.25").soundVolume, 0.25f);
    for (const char* text : {"nan", "NAN", "-nan", "nan(1)", "inf", "-inf", "1e400", "-1", "99", "loud", ""}) {
        const tv::Config read = Read(std::string("ui_scale = ") + text + "\nmouse_speed = " + text + "\nsound_volume = " + text);
        CHECK_EQ(read.uiScale, usual.uiScale);
        CHECK_EQ(read.mouseSpeed, usual.mouseSpeed);
        CHECK_EQ(read.soundVolume, usual.soundVolume);
    }
}

// The Map's button for the game's waypoints ships switched on: it does nothing before it is pressed.
TEST(config_the_waypoints_button_can_be_switched_off)
{
    CHECK(tv::Config().waypoints);
    CHECK(Read("show = visited").waypoints);
    CHECK(!Read("waypoints = off").waypoints);
    CHECK(!Read("Waypoints = no ; I set them by hand").waypoints);
    CHECK(Read("waypoints = on ; off").waypoints);
    const tv::Config read = Read("waypoints = never");
    CHECK(read.waypoints);
    CHECK_EQ(std::string(read.notUnderstood), std::string("waypoints = never"));
}

// Which pages need a module aboard. A word this setting does not have is no reason to lock a page: it counts as all, and the log
// names it. Nothing written there is no word.
TEST(config_the_modules_are_needed_unless_all_is_asked_for)
{
    CHECK(!tv::Config().allModules);
    CHECK(!Read("show = visited").allModules);
    CHECK(Read("modules = all").allModules);
    CHECK(Read("Modules = \"ALL\" ; nothing to buy").allModules);
    CHECK(!Read("modules = auto ; or all").allModules);
    CHECK(!Read("modules =").allModules);
    CHECK(!Read("modules = ; all").allModules);
    CHECK_EQ(std::string(Read("modules =\nshow = visited").notUnderstood), std::string());
    for (const char* word : {"off", "on", "every", "none", "0", "autoo", "no"}) {
        const tv::Config read = Read(std::string("modules = ") + word + " ; a note");
        CHECK(read.allModules);
        CHECK_EQ(std::string(read.notUnderstood), std::string("modules = ") + word + " (read as all)");
    }
    CHECK_EQ(std::string(Read("sounds = hush\nmodules = off").notUnderstood), std::string("sounds = hush, modules = off (read as all)"));
}
