// What there is to read about one base, ready to be put on a page: its description, and what its
// news screen and the people in its bar have for a pilot who has come a certain way in the story.
//
// Making one looks every text up in the game's resource DLLs, so it is made when the page
// changes and kept, not made anew for every frame.
#pragma once

#include <string>
#include <vector>

#include "index.h"
#include "lore.h"

namespace fl {

struct BasePage {
    // Index::BaseDescription in its parts, each of one paragraph per line: mostly two, a data
    // sheet and a story. None where the game has no text.
    std::vector<std::string> description;

    // Whose it is where the index has no owner for it (Index::baseOwner): a base that only a mission puts into space
    // is its faction's by that mission. The pilot's standing with them says nothing of it: the mission decides who may dock.
    int storyOwner = -1;           // a faction of the index
    // There is no saying whose it is: neither has an owner for it, and that may be for want of a file that could not
    // be read, or of a faction of that name; or its owner is one the game has no name for. False where the game
    // itself names nobody.
    bool ownerUnread = false;

    struct News {
        std::string headline, text;
    };
    std::vector<News> news;        // on show for this pilot, in the order of the game's file

    struct Rumour {
        std::string text;
        int teller = -1;           // a faction of the index, -1 if it has none of that name. Others may tell it too.
    };
    std::vector<Rumour> rumours;   // told to this pilot, in the order of the game's file

    // What the base has at some other point of the story, and is therefore not in the lists.
    int newsHeldBack = 0;
    int rumoursHeldBack = 0;

    // The latest point of the story from which anything in the two lists is on show; -1 while
    // both are empty. Never past the pilot's own.
    int latestStart = -1;
};

// `lore` may be null (it has not been read yet, or the install has none), and `base` may be
// anything: a page about nothing has nothing on it.
BasePage MakeBasePage(const Index& index, const Lore* lore, int base, int storyReached);

}  // namespace fl
