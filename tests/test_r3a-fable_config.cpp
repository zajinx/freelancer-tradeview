// The plugin's settings as a player may well write them: a note after the value, other words for "no", a key the
// window needs itself, a file saved with a mark at its beginning. (From the second review of 0.5.0.)
#include "testing.h"

#include <windows.h>

#include <fstream>
#include <string>

#include "plugin/config.h"

namespace {

// The settings as they are after reading a TradeView.ini that holds exactly these bytes.
tv::Config ReadBytes(const std::string& bytes)
{
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, file, MAX_PATH);
    wchar_t* const dot = wcsrchr(file, L'.');
    CHECK(dot != nullptr && wcslen(dot) == 4);
    wcscpy_s(dot, 5, L".ini");
    std::ofstream(file, std::ios::binary) << bytes;
    tv::g_cfg = tv::Config();
    tv::LoadConfig(nullptr);
    CHECK(tv::g_cfg.iniFound);
    DeleteFileW(file);
    const tv::Config read = tv::g_cfg;
    tv::g_cfg = tv::Config();
    return read;
}

tv::Config Read(const std::string& lines)
{
    return ReadBytes("[TradeView]\r\n" + lines + "\r\n");
}

}  // namespace

// The game's own ini files take a note after a value ("RP8.dll ; note"), and players write them. Windows hands
// the plugin the whole rest of the line, cut at 15 letters: "off ; no databa". That is not "off", and for this
// setting anything that is not "off", "no" or "0" means on: the memory is kept although the player said no.
TEST(r3a_fable_config_remember_off_with_a_note_after_it_is_off)
{
    CHECK(!Read("remember = off").remember);
    CHECK(!Read("remember = off ; no database, please").remember);
    CHECK(!Read("remember = off\t; no database").remember);
    CHECK(!Read("remember = 0 ; no database").remember);
}

TEST(r3a_fable_config_the_usual_words_for_no_switch_off)
{
    for (const char* word : {"off", "no", "0", "false", "False"})
        CHECK(!Read(std::string("remember = ") + word).remember);
    for (const char* word : {"off", "0", "no", "false"})
        CHECK(!Read(std::string("sounds = ") + word).sounds);
    CHECK(!Read("sounds = off ; quiet").sounds);
}

// Esc closes the window and the mouse buttons work it; as the hotkey they would also open it, and the hotkey is
// kept from the game for good, so Esc would never reach the game again.
TEST(r3a_fable_config_a_hotkey_that_the_window_itself_needs_is_refused)
{
    const tv::Config usual;
    CHECK_EQ(Read("hotkey = 123").hotkey, 123);  // F12: any ordinary key is taken
    for (const int key : {VK_ESCAPE, VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        CHECK_EQ(Read("hotkey = " + std::to_string(key)).hotkey, usual.hotkey);
}

// Every setting that is on or off takes the same words, in capitals or not, with a note after them or not.
TEST(r3a_fable_config_every_switch_takes_the_same_words)
{
    const tv::Config usual;
    const struct { const char* name; bool tv::Config::*value; } switches[] = {
        {"remember", &tv::Config::remember}, {"sounds", &tv::Config::sounds}, {"diagnostics", &tv::Config::diagnostics}, {"diagnostics_tab", &tv::Config::diagnosticsTab}};
    for (const auto& one : switches) {
        const std::string name = one.name;
        for (const char* word : {"on", "ON", "1", "yes", "Yes", "true", "TRUE", "on ; as it was", "yes;", "true\t; note", "\"on\"", "\"on\" ; note", "on # note"})
            CHECK(Read(name + " = " + word).*one.value);
        for (const char* word : {"off", "OFF", "0", "no", "No", "false", "FALSE", "off ; a note that is longer than the word", "no;", "0\t; note", "\"off\"", "\"off\" ; note", "off # note"})
            CHECK(!(Read(name + " = " + word).*one.value));
        for (const char* word : {"", ";", "; off", "offf", "of", "nope", "2", "-1", "maybe ; off"})
            CHECK_EQ(Read(name + " = " + word).*one.value, usual.*one.value);  // not understood: as it ships
    }
    CHECK(Read("sounds = game").sounds);  // the word the shipped file has
    CHECK(Read("sounds = GAME ; the game's own").sounds);
}

// What was not understood is there for the log to say, and what was understood is not.
TEST(r3a_fable_config_what_is_not_understood_is_said)
{
    CHECK_EQ(std::string(Read("remember = off ; note\r\nsounds = game\r\ndiagnostics = 1\r\nhotkey = 123").notUnderstood), "");
    CHECK_EQ(std::string(Read("remember =\r\nsounds = ; nothing").notUnderstood), "");  // nothing there is nothing to understand
    CHECK_EQ(std::string(Read("remember = offf ; note").notUnderstood), "remember = offf");
    CHECK_EQ(std::string(Read("sounds = quiet\r\ndiagnostics_tab = 7\r\nhotkey = 27").notUnderstood), "hotkey = 27, diagnostics_tab = 7, sounds = quiet");
    CHECK_EQ(std::string(Read("hotkey = F12").notUnderstood), "hotkey = F12");
    CHECK_EQ(std::string(Read("hotkey = 256").notUnderstood), "hotkey = 256");
    // However much there is, it stays inside its room, and is text the log can take.
    const std::string much(60, 'x');
    const tv::Config read = Read("hotkey = " + much + "\r\nremember = " + much + "\r\nsounds = " + much + "\r\ndiagnostics = " + much + "\r\ndiagnostics_tab = " + much);
    CHECK(strlen(read.notUnderstood) < sizeof(read.notUnderstood));
    CHECK(std::string(read.notUnderstood).find("hotkey = xxx") == 0);
}

// Saved as "UTF-8 with BOM" by an editor, a file whose first line is the section is not read at all: Windows
// takes the three bytes for part of the section's name. (The shipped file begins with a note, which takes the
// damage instead; a file a player wrote from nothing, or cut down, need not.)
TEST(r3a_fable_config_a_file_that_begins_with_a_byte_order_mark_is_still_read)
{
    const tv::Config read = ReadBytes("\xEF\xBB\xBF[TradeView]\r\nshow = all\r\nremember = off\r\nhotkey = 123\r\n");
    CHECK(read.showAll);
    CHECK(!read.remember);
    CHECK_EQ(read.hotkey, 123);

    // The same file with everything a line can have, read as Windows reads one without the mark.
    const std::string lines = "[TradeView]\r\n; show = visited\r\n\r\n  SHOW\t=  \"all\"  \nhotkey = 0x7B\r\nhotkey = 119\r\nui_scale = 1.5\r\nfade_ms = 40 ; short\r\n"
                              "fade_ms_ = 1\r\nfont = 'system'\r\nsound_volume = \r\nmouse = window\r\nno equals sign\r\nlive = probe\r\nlog_level = -3\r\n"
                              "[Other]\r\nmouse_speed = 3\r\n[TradeView]\r\nmouse_speed = 4\r\ntest_exe_dir = C:\\somewhere";
    const tv::Config marked = ReadBytes("\xEF\xBB\xBF" + lines), plain = ReadBytes(lines);
    CHECK(plain.showAll && plain.hotkey == 123 && plain.fadeMs == 40 && !plain.gameFont && plain.liveProbe && plain.uiScale == 1.5f && plain.logLevel == -3);
    CHECK_EQ(marked.hotkey, plain.hotkey);
    CHECK_EQ(marked.uiScale, plain.uiScale);
    CHECK_EQ(marked.mouseSpeed, plain.mouseSpeed);
    CHECK_EQ(marked.soundVolume, plain.soundVolume);
    CHECK_EQ(marked.fadeMs, plain.fadeMs);
    CHECK_EQ(marked.logLevel, plain.logLevel);
    CHECK(marked.mouseMode == plain.mouseMode && marked.showAll == plain.showAll && marked.gameFont == plain.gameFont && marked.liveProbe == plain.liveProbe);
    CHECK(wcscmp(marked.testExeDir, plain.testExeDir) == 0);
    CHECK(ReadBytes("\xEF\xBB\xBF; a note first\r\n[TradeView]\r\nshow = all\r\n").showAll);
    CHECK(!ReadBytes("\xEF\xBB\xBF").showAll);
    CHECK(!ReadBytes("\xEF\xBB\xBF[TradeView").showAll);
    CHECK(!ReadBytes("\xEF\xBB\xBF[TradeView]").showAll);
}

// Sound as it is: what cannot be understood leaves the probe off and the numbers as they were.
TEST(r3a_fable_config_what_is_not_understood_falls_on_the_safe_side)
{
    const tv::Config usual;
    CHECK(Read("live = probe ; first test").liveProbe);
    CHECK(!Read("live = on").liveProbe);
    CHECK(!Read("live = 1").liveProbe);
    CHECK(Read("live = PROBE").liveProbe);
    CHECK(Read("show = \"all\"").showAll);        // Windows takes the quotes off
    CHECK(!Read("show = everything").showAll);    // the lesser of the two
    CHECK_EQ(Read("fade_ms = -5").fadeMs, usual.fadeMs);
    CHECK_EQ(Read("fade_ms = 999999").fadeMs, usual.fadeMs);
    CHECK_EQ(Read("hotkey = 0").hotkey, usual.hotkey);
    CHECK_EQ(Read("hotkey = 70000").hotkey, usual.hotkey);
    CHECK_EQ(Read("hotkey = F12").hotkey, usual.hotkey);
    CHECK_EQ(Read("hotkey = 0x7B").hotkey, 123);  // Windows reads hexadecimal too

    // A file of noise, and one with the section twice and keys nobody knows.
    std::string noise;
    unsigned seed = 7;
    for (int i = 0; i < 4096; ++i) {
        seed = seed * 1664525u + 1013904223u;
        noise += static_cast<char>(seed >> 24);
    }
    const tv::Config fromNoise = ReadBytes(noise);
    CHECK_EQ(fromNoise.hotkey, usual.hotkey);
    CHECK(fromNoise.showAll == usual.showAll && fromNoise.remember == usual.remember && !fromNoise.liveProbe);
    const tv::Config twice = Read("show = all\r\nnobody_knows_this = 1\r\n[Other]\r\nshow = visited\r\n[TradeView]\r\nshow = visited");
    CHECK(twice.showAll);  // the first one counts
}
