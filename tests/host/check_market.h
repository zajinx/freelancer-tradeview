// Checks of the Market page (src/plugin/ui/market_tab.cpp). Part of host.cpp, which calls CheckMarket once, right after
// CheckDatabase. It leaves the window open on any tab, and the game's last save as it was.
//
// There is a living market only with the ship's memory. In a run without it (the ini says remember = off) the page has to say so, and to
// show nothing. What it shows with it, and that this follows the saves, is for -Live economy (check_economy_writer.h).
#pragma once

void CheckMarket(const Run& run)
{
    const size_t before = LogEnd();
    Check(ClickLogged("ui: tab 'Market'") && WaitForLog("ui: showing tab 'Market'", 10), "market: the page comes up");
    RenderFrames(8);
    if (run.remember) {
        Check(LogHasSince(before, "ui: market: ") && LogHas("data: economy: preview, strength 1.00, "), "market: it shows what the background thread has worked out (%s)",
              LogLastLine("data: economy: ").c_str());
    } else {
        Check(LogHas("data: economy: preview, but there is no living market without the memory of the saves, and that is switched off (remember = off)") &&
                  LogHasSince(before, "ui: market: there is no living market without the memory (remember = off)"),
              "market: without the ship's memory there is none, and the page says so (%s)", LogLastLine("data: economy: ").c_str());
        Check(!LogHas("ui: market: moved: ") && !LogHas("ui: market: runs: "), "market: and nothing is made up");
    }
    Picture(L"5a-market.png");
}
