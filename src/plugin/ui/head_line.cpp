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
    const std::string prices = "The prices are those of your own game's files; a server can have others.";
    if (!state.haveSave) {
        const std::string why = state.multiplayer ? "This is a multiplayer game. The server keeps your pilot, and TradeView knows only the single-player saves on\n"
                                                    "this computer, of which it could read none.\n"
                                                  : "TradeView reads who is flying, and where they have been, from the game's newest save on this computer, and\n"
                                                    "it could read none. That is so until a new game is first saved, and in multiplayer, where the server keeps your pilot.\n";
        if (state.showAll) {
            line.left = state.multiplayer ? "Multiplayer game: the server keeps your pilot, so who is flying is not known." : "No save game could be read, so who is flying is not known.";
            line.tone = HeadLine::Tone::Dim;
            line.more = why + "So your credits, hold, place and standings are not known.\n" + line.more + "\n" + prices;
        } else {
            line.left = state.multiplayer ? kServerKeepsPilot : kNoSave;
            line.tone = HeadLine::Tone::Warning;
            line.more = why + "So nothing counts as visited, and who is flying is not known either.\n"
                              "To see everything, set  show = all  in EXE\\TradeView.ini and start the game again.\n" + prices;
        }
        return line;
    }

    line.left = state.pilot;
    if (state.pilot.empty()) {
        line.left = "The save does not say who is flying.";
        line.tone = HeadLine::Tone::Dim;
    }
    std::string from = "Read from the game's newest save (" + state.saveName + ", " + state.savedAt + "); changes when the game writes one.";
    if (state.multiplayer) {
        // All the window knows of a pilot is about one the player is not flying now, and looks as if it were not.
        line.left = state.pilot.empty() ? "Multiplayer game, and the single-player save does not say who is flying." : "Multiplayer game, but this is your single-player pilot: " + state.pilot;
        line.tone = HeadLine::Tone::Warning;
        from = "This is a multiplayer game. The server keeps your pilot there, and TradeView does not know them.\n"
               "The pilot, credits, hold, standings, visited places and log in this window are those of your newest single-player save\n"
               "(" + state.saveName + ", " + state.savedAt + "). " + prices;
    }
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
