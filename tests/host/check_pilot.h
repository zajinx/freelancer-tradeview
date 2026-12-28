// Overlay test: the pilot read from the save game, the pilot's log, the rumours and news, the
// sounds, and the two tabs that came with them.
// Included by host.cpp inside its unnamed namespace, after the helpers, and called at the end of
// WalkTheTabs with the window open.
//
// What the made-up save games say (the hand-made install, and a save folder of the test's own):
//   The pilot is Trent, level 4, with 12,345 credits and a Test Fighter, the mini install's one
//   ship (hold 35), which carries nothing that takes room. li_n_grp, who own Planet Alpha, regard
//   him at -0.70 (hostile); li_p_grp, who own Beta Station, at 0.65 (friendly). Gamma Outpost and
//   Delta Base have no owner the index knows. Closed to him: the jump hole Aa01_to_Cc01_hole.
//   At first (AutoSave.fl is two-systems.fl) he is docked at Beta Station and has landed on Planet
//   Alpha and Beta Station only.
//   Where run.saveFrom is set, the test has by now written four-systems.fl over that: he is in
//   space in Delta and has landed on all four bases. With show = all (run.everything) every base
//   is listed whatever the save says.
// On a real install's data (run.miniData false) with the made-up saves, the save's system is not
// one of that install's; with a real save folder, nothing here knows what the save holds.

void CheckPilotAndSounds(const Run& run)
{
    // Who is flying, out of the same save that says where they have been.
    const bool ownSaves = !run.saveFrom.empty();
    if (run.miniData && ownSaves) {
        Check(LogHas("data: pilot: Trent, level 4, 12,345 credits, Test Fighter (hold 35, 0 taken), docked at Beta Station in Beta; "
                     "standing with 2 factions, 1 closed connections"),
              "pilot: read from the newest save game: name, level, credits, ship, hold, where, standing, closed connections");
        Check(LogHas("ui: pilot line: Trent  \xC2\xB7  level 4  \xC2\xB7  12,345 credits  \xC2\xB7  Test Fighter, hold 35  \xC2\xB7  docked at Beta Station, Beta"),
              "pilot: the line above the tabs says who is flying, in what, and where");
        Check(LogHas("data: pilot: Trent, level 4, 12,345 credits, Test Fighter (hold 35, 0 taken), in space in Delta"),
              "pilot: the newer save game moves the pilot (in space in Delta)");
        Check(LogHas("\xC2\xB7  in space, Delta"), "pilot: the line above the tabs follows");
    } else {
        Check(LogHas("data: pilot: "), "pilot: read from the newest save game");
        Check(LogHas("ui: pilot line: "), "pilot: the line above the tabs says who is flying");
    }
    if (run.everything)
        Check(LogHas("data: pilot: ") && !LogHas("data: visited:"), "show = all: the save game is still read for the pilot, but not for what was visited");

    // Every save in the folder, for the log. The test's own folder holds four that count (Restart.fl does not).
    Check(WaitForLogSeconds("data: career: ", 10), "log: the save games were read for the pilot's log");
    if (ownSaves) {
        const std::string career = LogLastWord("data: career: ", '\r');  // the last time: they are read again when the game saves
        Check(career.find("4 save games read") == 0 && career.find(", 0 could not be read") != std::string::npos,
              "log: four save games, Restart.fl left out (%s)", career.c_str());
    }

    // What people say and what the news screens show.
    Check(LogHas("data: lore: "), "lore: rumours and news were read");
    if (run.miniData)
        Check(LogHas("data: lore: 4 rumours at 4 bases and 4 news items"), "lore: the hand-made install's four rumours and four news items");
    else
        Check(LogLastNumber("data: lore: ") > 1000, "lore: the install's rumours (%d)", LogLastNumber("data: lore: "));

    // The picture behind the game's own universe map, for the Map tab.
    if (run.miniData)
        Check(LogHas("data: map: the game's universe map picture, 16 x 16") && LogHas("ui: map: the game's map picture is on a texture, 16 x 16"),
              "map: the game's own map picture was read and is on a texture");
    else
        Check(LogHas("data: map: the game's universe map picture, 1024 x 1024") && LogHas("ui: map: the game's map picture is on a texture, 1024 x 1024"),
              "map: the game's own map picture was read and is on a texture");

    // The game's own interface sounds, played through Windows with every sample at zero.
    Check(LogHas("data: sounds: 5 of 5 read") && LogHas("(played silent: test_sound_silent)"), "sounds: all five were read, and the test plays them silent");
    // The window makes no sound before the sounds have been read; with a real install's data, or
    // data held back, the test has the window open sooner than that.
    if (run.miniData && !run.slowData)
        Check(LogHas("sound: 'open' played for the first time"), "sounds: opening the window plays one");
    Check(LogHas("sound: 'tab' played for the first time"), "sounds: bringing up another tab plays one");
    Check(LogHas("sound: 'select' played for the first time"), "sounds: pressing something plays one");
    Check(!LogHas("sound: Windows would not play") && !LogHas("sound: fault"), "sounds: Windows played every one of them");

    // The two new tabs are in the bar and come up.
    const int selects = LogCount("sound: asked for 'select'"), tabs = LogCount("sound: asked for 'tab'");
    Check(ClickLogged("ui: tab 'Map'") && WaitForLog("ui: showing tab 'Map'", 10), "tabs: a click brings up Map");
    RenderFrames(3);
    // One press, one sound: the second would cut the first off.
    Check(LogCount("sound: asked for 'tab'") == tabs + 1 && LogCount("sound: asked for 'select'") == selects,
          "sounds: a press on a tab makes the tab's sound and no other (%d tab, %d select)", LogCount("sound: asked for 'tab'") - tabs,
          LogCount("sound: asked for 'select'") - selects);
    Check(ClickLogged("ui: tab 'Log'") && WaitForLog("ui: showing tab 'Log'", 10), "tabs: a click brings up Log");
    RenderFrames(3);
}
