// The shipped TradeView.ini says at its top that a note may follow after a ;. That goes for every setting: the
// switches (test_r3a-fable_config.cpp), those that are a word (show, font, mouse, live) and the numbers. And what the
// plugin makes nothing of is named in the log. (From the check of the second round of fixes to 0.5.0, c3h-fable.)
#include "testing.h"

#include <windows.h>

#include <fstream>
#include <string>

#include "plugin/config.h"

namespace {

tv::Config ReadLines(const std::string& lines)
{
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, file, MAX_PATH);
    wchar_t* const dot = wcsrchr(file, L'.');
    CHECK(dot != nullptr && wcslen(dot) == 4);
    wcscpy_s(dot, 5, L".ini");
    std::ofstream(file, std::ios::binary) << ("[TradeView]\r\n" + lines + "\r\n");
    tv::g_cfg = tv::Config();
    tv::LoadConfig(nullptr);
    CHECK(tv::g_cfg.iniFound);
    DeleteFileW(file);
    const tv::Config read = tv::g_cfg;
    tv::g_cfg = tv::Config();
    return read;
}

}  // namespace

// The four settings that are a word, written the way the file's own third line allows.
TEST(c3h_fable_config_a_word_setting_with_a_note_after_it_is_still_that_word)
{
    CHECK(ReadLines("show = all ; everything, please").showAll);
    CHECK(!ReadLines("font = system ; the game's is too thin for me").gameFont);
    CHECK(ReadLines("mouse = window ; the other way stutters here").mouseMode == tv::MouseMode::Window);
    CHECK(ReadLines("mouse = dinput\t; only that").mouseMode == tv::MouseMode::DirectInput);
    CHECK(ReadLines("live = probe ; for the first test").liveProbe);
}

// And a word nobody knows is named in the log like a switch nobody understands, not taken for the other choice
// without a word.
TEST(c3h_fable_config_a_word_setting_nobody_knows_is_said)
{
    CHECK(std::string(ReadLines("show = everything").notUnderstood).find("show = everything") != std::string::npos);
    CHECK(std::string(ReadLines("mouse = windows").notUnderstood).find("mouse = windows") != std::string::npos);
    CHECK(std::string(ReadLines("font = sytem").notUnderstood).find("font = sytem") != std::string::npos);
    CHECK(std::string(ReadLines("live = on").notUnderstood).find("live = on") != std::string::npos);
}

// Those words are not said, whether the setting is written as it ships, the other way, or not at all.
TEST(c3h_fable_config_a_word_setting_that_is_understood_is_not_said)
{
    CHECK_EQ(std::string(ReadLines("show = visited\r\nfont = game\r\nmouse = auto\r\nlive = off").notUnderstood), "");
    CHECK_EQ(std::string(ReadLines("SHOW = All;\r\nfont = \"System\" ; note\r\nmouse = WINDOW\r\nlive = Probe").notUnderstood), "");
    CHECK_EQ(std::string(ReadLines("show =\r\nfont = ; nothing\r\nmouse = \r\nlive = no").notUnderstood), "");
}

// A number with a note after it is that number. What is not a number, or one the setting has no use for, is said;
// "1,5" is what 1.5 looks like in half of Europe, and was read as 1.
TEST(c3h_fable_config_numbers_take_a_note_and_are_said_when_they_are_none)
{
    const tv::Config usual;
    const tv::Config noted = ReadLines("hotkey = 123 ; F12\r\nui_scale = 1.5 ; larger\r\nfade_ms = 0;none\r\nsound_volume = 0.5\t; half\r\nmouse_speed = \"2\" ; fast\r\nlog_level = 2 # more");
    CHECK_EQ(noted.hotkey, 123);
    CHECK_EQ(noted.uiScale, 1.5f);
    CHECK_EQ(noted.fadeMs, 0);
    CHECK_EQ(noted.soundVolume, 0.5f);
    CHECK_EQ(noted.mouseSpeed, 2.0f);
    CHECK_EQ(noted.logLevel, 2);
    CHECK_EQ(std::string(noted.notUnderstood), "");

    const tv::Config wrong = ReadLines("ui_scale = 1,5\r\nfade_ms = quick\r\nsound_volume = 5 ; loud\r\nmouse_speed = nan\r\nlog_level = all");
    CHECK_EQ(wrong.uiScale, usual.uiScale);
    CHECK_EQ(wrong.fadeMs, usual.fadeMs);
    CHECK_EQ(wrong.soundVolume, usual.soundVolume);
    CHECK_EQ(wrong.mouseSpeed, usual.mouseSpeed);
    CHECK_EQ(wrong.logLevel, usual.logLevel);
    CHECK_EQ(std::string(wrong.notUnderstood), "ui_scale = 1,5, mouse_speed = nan, log_level = all, fade_ms = quick, sound_volume = 5");
}

// Every setting wrong at once: there is room to name them all.
TEST(c3h_fable_config_however_many_are_wrong_each_is_said)
{
    std::string lines;
    const char* const names[] = {"show", "hotkey", "ui_scale", "font", "fade_ms", "sounds", "sound_volume", "remember", "economy", "economy_strength", "modules", "mouse_speed", "mouse", "log_level", "diagnostics", "diagnostics_tab", "live"};
    for (const char* name : names)
        lines += std::string(name) + " = " + std::string(30, 'x') + " ; note\r\n";
    const std::string said = ReadLines(lines).notUnderstood;
    for (const char* name : names)
        CHECK((", " + said).find(std::string(", ") + name + " = xxx") != std::string::npos);
}
