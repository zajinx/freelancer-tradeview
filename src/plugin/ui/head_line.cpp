#include "head_line.h"

namespace tv::ui {
namespace {

std::string Counted(unsigned count, const char* what) { return std::to_string(count) + " " + what + (count == 1 ? "" : "s"); }

}  // namespace

HeadLine MakeHeadLine(const HeadState& state)
{
    HeadLine line;
    if (state.showAll) {
        line.right = {"every base and system", "every base"};
        line.more = "Showing every base and system, visited or not.";
    }
    if (state.failed)
        return line;  // the page says what went wrong
    if (!state.read) {
        line.left = "Reading the game's last save...";
        line.tone = HeadLine::Tone::Dim;
        if (!state.showAll) {
            line.right = {"only where you have been"};
            line.more = "Only where you have been: looking at the game's last save...";
        }
        return line;
    }

    const std::string everything = "\nTo see everything instead, set  show = all  in TradeView.ini.";
    if (!state.haveSave) {
        if (state.showAll) {
            line.left = "No save game could be read, so who is flying is not known.";
            line.tone = HeadLine::Tone::Dim;
        } else {
            line.left = "No save game was found, so nothing counts as visited yet.";
            line.tone = HeadLine::Tone::Warning;
            line.more = "TradeView lists the bases you have landed on, and reads which those are, and who is flying, from the\n"
                        "game's newest save. No save game could be read, so who is flying is not known either." + everything;
        }
        return line;
    }

    line.left = state.pilot;
    if (state.pilot.empty()) {
        line.left = "The save does not say who is flying.";
        line.tone = HeadLine::Tone::Dim;
    }
    const std::string from = "Read from the game's newest save (" + state.saveName + ", " + state.savedAt + "); changes when the game writes one.";
    if (state.showAll) {
        line.more = from + "\n" + line.more;
        return line;
    }
    const std::string bases = Counted(state.bases, "base"), systems = Counted(state.systems, "system");
    const std::string save = "save " + state.savedAt, dot = "  \xC2\xB7  ";
    line.right = {bases + " in " + systems + dot + save, bases + dot + save, save};
    line.more = from + "\nOnly where you have been: " + bases + " in " + systems +
                ", as of that save.\n"
                "TradeView lists the bases you have landed on, and counts jumps through the systems and jump holes\n"
                "you know. A new base turns up after the game next saves." + everything;
    return line;
}

}  // namespace tv::ui
