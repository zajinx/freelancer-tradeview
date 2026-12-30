// The bases no ship of a player can land at (src/fldata/landing.h), looked up on the pages that still have them, with
// show = all: Items and Stations say why, and the Map has the ones with moorings and not the ones nothing leads to.
// In the hand-made install those are Beta Miner and, nowhere in space, Gamma Wreck and Delta Hideout; in a real one
// the fifteen that are called Asteroid Miner, and among others the four scenes behind the main menu, which all are
// Planet Manhattan in New York. Included by host.cpp; starts and ends with any tab up.
void CheckWhereNobodyLands(const Run& run)
{
    if (!run.everything)
        return;
    const std::string moorings = "Player ships cannot land here: there are only moorings, for transports and other big ships.";
    // Such bases stand at the end of the list: a good that few enough others sell for the page to have them all in sight.
    const char* const good = run.miniData ? "Gold" : "Beryllium";
    const std::string miner = run.miniData ? "Beta Miner" : "Asteroid Miner";
    const auto times = [](const std::string& text, const std::string& what) {
        int count = 0;
        for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size()))
            ++count;
        return count;
    };

    // --- Items: in the list, after the others, grey, with the reason at the pointer
    Check(BringUp("Items"), "nobody lands: Items comes up");
    SearchItems(run.miniData ? "GOLD" : "BERYLLIUM");
    const std::string said = LogLastWord((std::string("ui: item '") + good + "' " + (run.miniData ? "buyers" : "sellers") + ": no ship can land at ").c_str(), '\r');
    Check(said.find(moorings) != std::string::npos, "nobody lands: %s's page knows where no ship can (%s)", good, said.c_str());
    float x = 0, y = 0;
    if (Check(LogLastPoint(("'" + miner + "' (out of reach) centre at ").c_str(), &x, &y), "nobody lands: %s is in the list, out of reach", miner.c_str())) {
        MovePointerTo(x, y);
        RenderFor(800);  // the pointer has to rest for a moment
    }
    SaveView(L"8a-nobody-lands-items.png");

    // --- Stations: under its name. A press on the row leads there, and lets go of a system the list was kept to.
    const size_t there = LogEnd();
    ClickPolled();
    RenderFrames(6);
    Check(LogHasSince(there, ("ui: station tab: asked to show base '" + miner + "'").c_str()) && ClickLogged("ui: station filter box"), "nobody lands: from there to its page in Stations");
    PostKey(VK_END);
    for (int i = 0; i < 24; ++i)
        PostKey(VK_BACK);
    RenderFrames(60);
    TypeFilter(run.miniData ? "MINER" : "ASTEROID MINER");
    RenderFrames(4);
    Check(LogLastNumber("ui: stations: ") == (run.miniData ? 1 : 15), "nobody lands: with everything shown the list still has them (%d)", LogLastNumber("ui: stations: "));
    const std::string header = LogLastWord(("ui: station '" + miner + "' header: ").c_str(), '\r');
    Check(header.find(moorings) != std::string::npos, "nobody lands: the page of %s says so (%s)", miner.c_str(), header.c_str());
    SaveView(L"8b-nobody-lands-stations.png");

    // --- the Map
    Check(BringUp("Map"), "nobody lands: the Map comes up");
    const std::string system = run.miniData ? "Beta" : "New York";
    const size_t off = LogEnd();
    if (LogLastPoint(("ui: map: '" + system + "' centre at ").c_str(), &x, &y))
        RestOnTheMap(x, y, system);
    SaveView(L"8c-nobody-lands-map.png");
    const std::string says = LogLastLine("ui: map: says of it: ");
    Check(LogHasSince(off, ("ui: map: pointing at '" + system + "': ").c_str()), "nobody lands: the pointer is on %s", system.c_str());
    if (run.miniData)
        Check(says.find("Player ships cannot land at Beta Miner: there are only moorings") != std::string::npos, "nobody lands: the Map says it of Beta Miner (%s)", says.c_str());
    else
        Check(times(says, "Planet Manhattan") == 1, "nobody lands: Planet Manhattan is in New York once (%s)", says.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));  // off the map
    RenderFrames(3);
}
