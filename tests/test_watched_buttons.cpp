// Which presses of the mouse's buttons are clicks in the window, where Windows is asked for them once a frame
// (src/plugin/hooks/watched_buttons.h). The whole of it, in a window: scripts\run-host-test.ps1 -Mouse window.
#include "testing.h"

#include <string>

#include "plugin/hooks/watched_buttons.h"

namespace {

using tv::input::WatchedButtons;

struct Watching {
    WatchedButtons buttons;
    std::string told;

    auto Tell()
    {
        return [this](unsigned button, bool down) { told += (down ? "+" : "-") + std::to_string(button) + " "; };
    }
    std::string Look(unsigned down, unsigned pressed = 0)
    {
        told.clear();
        buttons.Look(down, pressed, Tell());
        return told;
    }
    std::string Leave()
    {
        told.clear();
        buttons.Leave(Tell());
        return told;
    }
};

}  // namespace

TEST(watched_buttons_a_press_and_its_end_are_told_once_each)
{
    Watching mouse;
    CHECK_EQ(mouse.Look(0), "");
    CHECK_EQ(mouse.Look(1, 1), "+0 ");
    CHECK_EQ(mouse.Look(1), "");
    CHECK_EQ(mouse.Look(3, 2), "+1 ");
    CHECK_EQ(mouse.Look(2), "-0 ");
    CHECK_EQ(mouse.Look(0), "-1 ");
    CHECK_EQ(mouse.Look(0), "");
}

TEST(watched_buttons_a_press_shorter_than_a_frame_counts)
{
    Watching mouse;
    mouse.Look(0);
    CHECK_EQ(mouse.Look(0, 1), "+0 -0 ");
    CHECK_EQ(mouse.Look(0), "");
}

TEST(watched_buttons_what_was_down_before_is_not_a_click)
{
    Watching mouse;
    CHECK_EQ(mouse.Look(1, 1), "");
    CHECK_EQ(mouse.Look(1), "");
    CHECK_EQ(mouse.Look(0), "");
    CHECK_EQ(mouse.Look(1, 1), "+0 ");

    // Nor a press that came and went before the watching began.
    Watching other;
    CHECK_EQ(other.Look(0, 1), "");
}

TEST(watched_buttons_leaving_lets_go_of_what_is_held)
{
    Watching mouse;
    mouse.Look(0);
    mouse.Look(5, 5);
    CHECK_EQ(mouse.Leave(), "-0 -2 ");
    CHECK_EQ(mouse.Leave(), "");
    CHECK_EQ(mouse.Look(5), "");  // still down: for something else now
    CHECK_EQ(mouse.Look(4), "");
    CHECK_EQ(mouse.Look(5, 1), "+0 ");
}
