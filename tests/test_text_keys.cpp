// Which presses of a key a text box is told of from here, because no window message told of them
// (src/plugin/hooks/text_keys.h). In the game's message loop a key the game makes use of never gets to the window.
#include "testing.h"

#include <string>

#include "plugin/hooks/text_keys.h"

namespace {

using tv::input::TextKeys;
using Tell = TextKeys::Tell;

const unsigned kBack = 0x08;

const char* Name(Tell tell)
{
    return tell == Tell::Press ? "press" : tell == Tell::Release ? "release" : tell == Tell::Tap ? "tap" : "nothing";
}

// As it is once the box has had the keyboard for a frame, with nothing down.
TextKeys Ready()
{
    TextKeys keys;
    keys.Look(kBack, false);
    return keys;
}

#define CHECK_TELL(actual, expected) CHECK_EQ(std::string(Name(actual)), std::string(Name(expected)))

TEST(text_keys_a_press_the_game_kept_is_seen_in_the_table)
{
    TextKeys keys = Ready();
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);  // Dear ImGui repeats a held key by itself
    CHECK_TELL(keys.Look(kBack, false), Tell::Release);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);
}

TEST(text_keys_a_press_that_came_by_message_counts_once)
{
    TextKeys keys = Ready();
    CHECK(keys.WentDown(kBack, false));
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    CHECK(keys.WentDown(kBack, true));
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// The game may keep the release as well: a key that stays down in the box would go on deleting.
TEST(text_keys_a_release_the_game_kept_is_seen_too)
{
    TextKeys keys = Ready();
    CHECK(keys.WentDown(kBack, false));
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, false), Tell::Release);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// A program that posts its keys to the window leaves the table as it was: what it presses it lets go itself.
TEST(text_keys_a_posted_press_lasts_until_its_release)
{
    TextKeys keys = Ready();
    CHECK(keys.WentDown(kBack, false));
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// Gone down and up again between two frames: the release gets to the window, and its press is missing.
TEST(text_keys_a_short_tap_is_known_by_its_release)
{
    TextKeys keys = Ready();
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Tap);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// What is down when the box gets the keyboard was not meant for it, nor is its release the end of a tap.
TEST(text_keys_what_was_down_before_does_not_count)
{
    TextKeys keys;
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);

    keys.Forget();
    keys.LetGo(kBack);  // let go before the first look
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// If the message comes after all it is the same press, and so is its character; the repeats behind it type on.
TEST(text_keys_a_message_that_comes_late)
{
    TextKeys keys = Ready();
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);
    CHECK(!keys.WentDown(kBack, false));
    CHECK(keys.WentDown(kBack, true));
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK(keys.WentDown(kBack, false));
}

// The character of a Backspace whose key nobody told of.
TEST(text_keys_a_character_without_its_key)
{
    TextKeys keys = Ready();
    CHECK(keys.Typed(kBack));
    CHECK_TELL(keys.Look(kBack, false), Tell::Tap);
    CHECK(keys.Typed(kBack));  // and with the key down in the table it is still one press
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);
    CHECK(!keys.Typed(kBack));
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, false), Tell::Release);
    CHECK(keys.Typed(kBack));  // and with its release behind it
    keys.LetGo(kBack);
    CHECK_TELL(keys.Look(kBack, false), Tell::Tap);
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

// Posted together, press and release both come before the character: it belongs to that press.
TEST(text_keys_a_character_behind_the_release)
{
    TextKeys keys = Ready();
    CHECK(keys.WentDown(kBack, false));
    keys.LetGo(kBack);
    CHECK(!keys.Typed(kBack));
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
}

TEST(text_keys_a_box_left_with_the_key_held)
{
    TextKeys keys = Ready();
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);
    CHECK(keys.Leave(kBack));
    CHECK(!keys.Leave(kBack));
    CHECK_TELL(keys.Look(kBack, true), Tell::Nothing);  // back in the box, and still the same press
    CHECK_TELL(keys.Look(kBack, false), Tell::Nothing);
    CHECK_TELL(keys.Look(kBack, true), Tell::Press);

    keys = Ready();
    CHECK(keys.WentDown(kBack, false));
    CHECK(!keys.Leave(kBack));  // its messages see to that one
    CHECK(!keys.Leave(4000));
}

TEST(text_keys_numbers_that_are_no_keys)
{
    TextKeys keys;
    CHECK(keys.WentDown(256, false));
    keys.LetGo(4000);
    CHECK(!keys.Typed(256));
    CHECK_TELL(keys.Look(256, true), Tell::Nothing);
}

// The rule itself: every press counts once, whichever of its messages the game keeps, and nothing is left down.
TEST(text_keys_every_press_counts_once)
{
    unsigned seed = 20261230;
    const auto any = [&](unsigned below) { seed = seed * 1664525u + 1013904223u; return (seed >> 16) % below; };
    TextKeys keys = Ready();
    int pressed = 0, counted = 0;
    bool boxHasItDown = false;
    const auto look = [&](bool down) {
        const Tell tell = keys.Look(kBack, down);
        counted += tell == Tell::Press || tell == Tell::Tap;
        if (tell == Tell::Press)
            boxHasItDown = true;
        if (tell == Tell::Release || tell == Tell::Tap)
            boxHasItDown = false;
    };
    for (int i = 0; i < 5000; ++i) {
        const bool pressKept = any(2) == 0, brief = any(4) == 0;
        const bool releaseKept = !brief && any(4) == 0;  // of a tap within one frame its release is all there is to know it by
        ++pressed;
        if (!pressKept && keys.WentDown(kBack, false)) {
            ++counted;
            boxHasItDown = true;
        }
        if (!brief)
            for (unsigned frames = 1 + any(4); frames > 0; --frames) {
                look(true);
                if (any(2) == 0)
                    keys.WentDown(kBack, true);
            }
        if (!releaseKept) {
            keys.LetGo(kBack);
            boxHasItDown = false;
        }
        look(false);
        CHECK(!boxHasItDown);
        CHECK_EQ(counted, pressed);
    }
}

}  // namespace
