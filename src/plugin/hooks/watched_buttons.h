// The buttons of the mouse, where the game does not read them in a way the plugin can listen to.
//
// Freelancer's window is sent next to no mouse messages (in fifty minutes of play there were four), so waiting for them
// leaves a window in which nothing can be clicked. What is left is to ask Windows once a frame which buttons are down.
//
// This is the bookkeeping alone, without a call to Windows: which presses are clicks in our window. A button that is down as
// the watching begins was pressed for something else, the ship's guns or another program, and counts once it has been let go.
#pragma once

namespace tv::input {

class WatchedButtons {
public:
    static constexpr unsigned kButtons = 5;  // as many as Dear ImGui knows
    static constexpr unsigned kAll = (1u << kButtons) - 1;

    // One bit a button: those that are down, and those that have gone down since the last look, however short that was.
    // `tell(button, down)` is called for every change, in the order in which they happened.
    template <typename Tell>
    void Look(unsigned down, unsigned pressed, Tell tell)
    {
        for (unsigned button = 0; button < kButtons; ++button) {
            const unsigned bit = 1u << button;
            const bool isDown = (down & bit) != 0;
            if ((m_notOurs & bit) != 0) {
                if (!isDown)
                    m_notOurs &= ~bit;
            } else if (isDown != ((m_told & bit) != 0)) {
                m_told ^= bit;
                tell(button, isDown);
            } else if (!isDown && (pressed & bit) != 0) {
                tell(button, true);
                tell(button, false);
            }
        }
    }

    // The watching is over for now. What was told to be down is let go, and what is down when it begins again is not ours.
    template <typename Tell>
    void Leave(Tell tell)
    {
        for (unsigned button = 0; button < kButtons; ++button)
            if ((m_told & (1u << button)) != 0)
                tell(button, false);
        m_told = 0;
        m_notOurs = kAll;
    }

private:
    unsigned m_told = 0;
    unsigned m_notOurs = kAll;
};

}  // namespace tv::input
