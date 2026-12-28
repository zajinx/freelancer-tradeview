// What a part of the page is about while the pointer is on its way there: see Linger::Now.
#pragma once

namespace tv::ui {

// Beside the map stands what is said about the system the pointer is on, with names in it that can be
// pressed. To press one the pointer has to leave that system, and on its way it comes over others. So the
// words stay for as long as the pointer is on them, and before that they give way only to a system the pointer rests
// on for a moment, or to none once it has been on none for a little longer.
class Linger {
public:
    // Each frame: what the pointer is on now (-1: on none of them), whether it is on the words, and the time in
    // seconds. Returns what the words are about.
    int Now(int pointed, bool onWords, double time)
    {
        if (about_ < 0 || pointed == about_ || onWords) {
            if (about_ < 0)
                about_ = pointed;
            next_ = about_;
            return about_;
        }
        if (pointed != next_) {
            next_ = pointed;
            since_ = time;
        }
        if (time - since_ >= (pointed >= 0 ? kAnother : kNone))
            about_ = pointed;
        return about_;
    }
    void Forget() { about_ = next_ = -1; }

    static constexpr double kAnother = 0.15, kNone = 0.6;

private:
    int about_ = -1;
    int next_ = -1;  // what will take its place if the pointer stays there...
    double since_ = 0.0;  // ...as it has since then
};

}  // namespace tv::ui
