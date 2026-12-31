// The keys a text box needs, and which presses of them no window message has told of.
//
// The game's message loop shows every key to the game before the window is given it. A key the game makes use of there
// is neither made into a character nor passed on, so the window never hears of that press: in flight Backspace folds the
// game's panels, and N asks for the objective wherever the player is ("engine" typed into a box came out as "egie").
// Windows notes all the same that the key is down, in the thread's own table of keys, as the loop takes the message out
// of the queue. So while a text box of ours has the keyboard that table is looked at once a frame, and what it knows
// more than the messages have told is handed to the box from here.
//
// Since there is a hook on the message loop (input_hook.cpp) those keys come by message after all, and this has nothing left
// to do but the first key of all, if it is quicker than the hook, and everything where Windows refuses the hook.
//
// This is the bookkeeping alone, without a call to Windows: which press has been told of, so that none counts twice.
#pragma once

namespace tv::input {

class TextKeys {
public:
    enum class Tell : unsigned char {
        Nothing,
        Press,    // it is down, and no message has said so
        Release,  // it has been let go
        Tap,      // it went down and has been let go again, and no message told of the first
    };

    // Begins anew: a key that is down now was pressed for something else, and counts once it has been let go.
    void Forget();
    // The same for one key, as the box loses the keyboard. True if its press was handed over from here and still needs an
    // end: the game may keep the release too, and nobody looks for it any more.
    bool Leave(unsigned key);

    // A message says that the key went down. False if that press has been handed over already: the message came after
    // all, and neither it nor the character made of it may count again. The repeats of a held key always may.
    bool WentDown(unsigned key, bool repeat);
    // A message says that it was let go. The press it ends may have been the game's, too short to be seen in the table.
    void LetGo(unsigned key);
    // A character came that only a press of this key makes. If nothing told of the press, it counts as one. True then.
    bool Typed(unsigned key);

    // What the table says of the key, once a frame: what the box is to be told.
    Tell Look(unsigned key, bool down);

private:
    enum class Is : unsigned char {
        NotKnown,     // not looked at yet
        DownBefore,
        Up,
        Down,         // and a message told of it
        DownBySight,  // and it was handed over from here
    };
    struct Key {
        Is is = Is::NotKnown;
        bool seenDown = false;  // Down: in the table as well, so that the table can say when it is let go
        bool missed = false;    // a press that no message told of is still to be handed over
        bool told = false;      // a message told of a press since the last look: its character may come behind its release
    };
    static constexpr unsigned kKeys = 256;
    Key m_keys[kKeys];
};

}  // namespace tv::input
