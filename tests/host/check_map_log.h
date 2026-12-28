// Overlay test: the Map tab and the Log tab.
// Included by host.cpp inside its unnamed namespace, after the helpers (Check, ClickLogged,
// WaitForLog, LogHas, LogLastNumber, LogLastPoint, MovePointerTo, RenderFrames, Capture, SavePng,
// PixelAt, ...) and called at the end of WalkTheTabs with the window open. See check_pilot.h for
// what the made-up save games say about the pilot at that point.
//
// The run's ini names a route (test_map_route), which the map puts in place of whatever is picked
// when F9 is pressed on it: gold from Planet Alpha to Delta Base. In the hand-made install that is
// two jumps by the hole from Alpha to Gamma, which is closed to the pilot, so the way is three:
// Alpha, Beta, Gamma, Delta.
//
// The map is drawn on the game's own picture of the sector. In the hand-made install that is four
// flat quarters (tests/fixtures/icons/make_icons.py), and the five systems stand side by side in
// the third row of its 16 by 16 cells, from the second cell on. The fifth, Epsilon, is one of those
// the game's own map never shows (visit = 128), so it is on this map only for a pilot who has been there.
//
// The made-up saves (tests/fixtures/saves/make_saves.py, "evening") are four: "First flight",
// Save1a02.fl, "Before the long haul", and AutoSave.fl.

// style::Accent, style::Bad, style::Text and style::Bright.
constexpr DWORD kMapAccent = 0xF5EA52, kMapBad = 0xF06054, kMapText = 0x87C3E0, kMapBright = 0xDCF4FF;

// The log from the last occurrence of `from` on: what a tab wrote when it last laid itself out.
std::string LogSince(const char* from)
{
    const std::string text = ReadLog();
    const size_t at = text.rfind(from);
    return at == std::string::npos ? std::string() : text.substr(at);
}

// Goes through the names the map last placed: how many there are, and how many of them lie on
// another one or reach out of the map.
void CountMapNames(int* placed, int* clashes)
{
    struct Box { float left, top, right, bottom; };
    std::vector<Box> boxes;
    *placed = *clashes = 0;
    const std::string text = LogSince("ui: map: laid out ");
    float width = 0, height = 0, left = 0, top = 0;
    if (sscanf(text.c_str(), "ui: map: laid out %fx%f at %f, %f", &width, &height, &left, &top) != 4) {
        *clashes = -1;
        return;
    }
    for (size_t at = text.find("; name at "); at != std::string::npos; at = text.find("; name at ", at + 1)) {
        Box box = {};
        if (sscanf(text.c_str() + at, "; name at %f, %f to %f, %f", &box.left, &box.top, &box.right, &box.bottom) != 4)
            continue;
        ++*placed;
        if (box.left < left || box.top < top || box.right > left + width || box.bottom > top + height)
            ++*clashes;
        for (const Box& other : boxes)
            if (box.left < other.right && other.left < box.right && box.top < other.bottom && other.top < box.bottom)
                ++*clashes;
        boxes.push_back(box);
    }
}

// The square the map's picture was last drawn in, and what its colours were multiplied by.
struct MapSquare {
    float left = 0, top = 0, right = 0, bottom = 0, light = 0;
    bool there = false;
};
MapSquare LastMapSquare()
{
    MapSquare square;
    square.there = sscanf(LogSince("ui: map: the game's picture at ").c_str(), "ui: map: the game's picture at %f, %f to %f, %f, dimmed to %f", &square.left,
                          &square.top, &square.right, &square.bottom, &square.light) == 5;
    return square;
}

// How many systems the map last placed, and how many of them are more than a pixel away from the
// middle of the cell of the game's grid that the game's data puts them in.
void CountMapCells(const MapSquare& square, int* systems, int* astray)
{
    *systems = *astray = 0;
    const float cell = (square.right - square.left) / 16.0f;
    std::string text = LogSince("ui: map: laid out ");
    text.resize(std::min(text.size(), text.find("ui: map: drawn with ")));  // where that report ends
    const std::string start = "ui: map: '", marker = "' centre at ";  // not the names in the column, which are "ui: map: link '..."
    for (size_t from = text.find(start); from != std::string::npos; from = text.find(start, from + 1)) {
        const size_t at = text.find(marker, from);
        if (at > text.find('\r', from))
            continue;
        float x = 0, y = 0, column = 0, row = 0;
        if (sscanf(text.c_str() + at, "' centre at %f, %f", &x, &y) != 2)
            continue;
        ++*systems;
        const size_t end = text.find('\r', at), cellAt = text.find("; in cell ", at);
        const bool said = cellAt < end && sscanf(text.c_str() + cellAt, "; in cell %f, %f", &column, &row) == 2;
        if (!said || std::abs(x + 0.5f - square.left - (column + 0.5f) * cell) > 1.01f || std::abs(y + 0.5f - square.top - (row + 0.5f) * cell) > 1.01f)
            ++*astray;
    }
}

// The systems a line of the log names after its last colon, as in "... over 2 jumps: A > B > C."
std::string WayIn(std::string line)
{
    line.resize(std::min(line.size(), line.find(" (through a closed connection)")));
    while (!line.empty() && (line.back() == '.' || line.back() == '\r'))
        line.pop_back();
    const size_t at = line.rfind(": ");
    return at == std::string::npos ? std::string() : line.substr(at + 2);
}

// Puts the pointer there and leaves it for as long as the column needs to take up the system it is on: it
// waits a moment, so that the pointer can cross other systems on its way to the names in the column.
void RestOnTheMap(float x, float y, const std::string& system)
{
    MovePointerTo(x, y);
    for (const ULONGLONG started = GetTickCount64(); LogLastWord("ui: map: pointing at '", '\'') != system && GetTickCount64() - started < 600;)
        RenderFrame();
    RenderFrames(2);
}

// What is said beside the map about a system can be pressed, and is still there when the pointer arrives.
// Starts with the pointer on Alpha.
void CheckTheColumnsNames()
{
    float x = 0, y = 0;
    const size_t before = LogEnd();
    const bool placed = LogLastPoint("ui: map: link 'Alpha Navy' centre at ", &x, &y);
    CheckNameLook("Map", "ui: map: link 'Alpha Navy'", 0.0f, false);  // soon after the pointer has left the map the column lets go of Alpha
    float alphaX = 0, alphaY = 0;
    LogLastPoint("ui: map: 'Alpha' centre at ", &alphaX, &alphaY);
    RestOnTheMap(alphaX, alphaY, "Alpha");
    // And now by way of the other systems, which lie side by side between Alpha and the column.
    for (const char* const name : {"Beta", "Gamma", "Delta"}) {
        float overX = 0, overY = 0;
        LogLastPoint((std::string("ui: map: '") + name + "' centre at ").c_str(), &overX, &overY);
        MovePointerTo(overX, overY);
    }
    MovePointerTo(x, y);
    RenderFrames(3);
    Check(placed && LogLastWord("ui: map: pointing at '", '\'') == "Alpha", "map: what is said of Alpha stays while the pointer crosses others on its way there (it is '%s')",
          LogLastWord("ui: map: pointing at '", '\'').c_str());
    SaveView(L"2m-map-column-name.png");
    ClickPolled();
    RenderFrames(4);
    Check(LogHasSince(before, "ui: showing tab 'Reputation'") && LogHasSince(before, "ui: reputation: asked to show 'Alpha Navy'"),
          "map: a faction that flies there leads to its page in Reputation");
    Check(ClickRoutes("ui: tab 'Map'"), "map: and back to the Map");
    if (LogLastPoint("ui: map: 'Alpha' centre at ", &x, &y))
        RestOnTheMap(x, y, "Alpha");
}

// The picture itself, and where the systems stand on it.
void CheckThePicture(const Run& run, const Image& shot)
{
    const MapSquare square = LastMapSquare();
    const float side = square.right - square.left;
    Check(square.there && side > 300.0f && std::abs(square.bottom - square.top - side) < 0.5f, "map: the game's own picture is behind it, a square of %.0f pixels", side);
    if (!square.there)
        return;
    int systems = 0, astray = 0;
    CountMapCells(square, &systems, &astray);
    Check(systems > 0 && astray == 0, "map: each of %d systems stands in the middle of its own cell of the game's grid (%d do not)", systems, astray);
    if (!run.miniData)
        return;
    const char* const names[] = {"Alpha", "Beta", "Gamma", "Delta"};
    bool placed = true;
    for (int i = 0; i < 4; ++i) {
        float x = 0, y = 0;
        placed = placed && LogLastPoint((std::string("ui: map: '") + names[i] + "' centre at ").c_str(), &x, &y) &&
                 std::abs(x + 0.5f - square.left - side * (static_cast<float>(i) + 1.5f) / 16.0f) <= 1.0f && std::abs(y + 0.5f - square.top - side * 2.5f / 16.0f) <= 1.0f;
    }
    Check(placed, "map: and in the cell the game's data names: Alpha to Delta in the third row, from the second cell on");

    // Dark blue, orange, teal, purple: a place in each quarter that is well below the systems.
    const struct { float across, down; int red, green, blue; const char* name; } quarters[] = {
        {0.25f, 0.43f, 0, 0, 132, "top left"}, {0.80f, 0.43f, 255, 130, 0, "top right"}, {0.25f, 0.80f, 0, 130, 132, "bottom left"}, {0.80f, 0.80f, 132, 0, 132, "bottom right"}};
    Check(square.light > 0.3f && square.light < 0.9f, "map: the picture is dimmed, to %.2f of its own light", square.light);
    for (const auto& quarter : quarters) {
        const auto dimmed = [&square](int value) { return static_cast<DWORD>(static_cast<float>(value) * square.light + 0.5f); };
        const DWORD expected = dimmed(quarter.red) << 16 | dimmed(quarter.green) << 8 | dimmed(quarter.blue);
        const float x = square.left + side * quarter.across, y = square.top + side * quarter.down;
        Check(PixelIs(shot, x, y, expected), "map: the picture's %s quarter is there, dimmed (0x%06lX, expected 0x%06lX)", quarter.name, PixelAt(shot, x, y), expected);
    }
}

// A route picked in Trade Routes and brought here with its own button: the map draws the way that tab found.
void CheckTheHandOver()
{
    const std::string log = ReadLog();
    const size_t dropped = log.rfind("ui: route dropped"), picked = log.rfind("ui: route picked: ");
    if (dropped != std::string::npos && picked != std::string::npos && dropped > picked) {
        // The routes' checks have just let go of the last one, so for now there is none.
        Check(ClickLogged("ui: tab 'Map'"), "map: the tab comes up again");
        RenderFrames(4);
        Check(LogSince("ui: map: laid out ").find("ui: map: no route picked\r") != std::string::npos, "map: with no route picked it says how to get one");
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        Image shot;
        Capture(&shot);
        SavePng(shot, L"2m-map-no-route.png");
    }
    Check(ClickRoutes("ui: tab 'Trade Routes'") && ClickRoutes("ui: route row 1") && ClickRoutes("ui: route button 'map'") && LogLastWord("ui: showing tab '", '\'') == "Map",
          "map: a route picked in Trade Routes is brought here by its button");
    const std::string there = WayIn(LogLastWord("ui: route says: Profit ", '\r')), here = WayIn(LogLastWord("ui: map: route: ", '\r'));
    Check(!there.empty() && here == there, "map: the way drawn is the one Trade Routes found (%s; there %s)", here.c_str(), there.c_str());
}

// Every two seconds the pilot's second ring runs outwards over the mark of the closed connection, half see-through: looks
// again until it has gone by. How many times it looked.
int LookForTheClosedMark(Image* shot, float x, float y)
{
    int looks = 1;
    for (; looks < 30 && !PixelIs(*shot, x, y, kMapBad); ++looks) {
        RenderFrames(4);
        Capture(shot);
    }
    return looks;
}

// Mostly the map would have found the same way by itself. Here it would not: Trade Routes is told
// not to avoid closed connections, and so goes from Alpha to Delta by the hole that is closed to
// the pilot, where the map alone goes around it by Beta. Only with everything shown is that hole known.
void CheckTheWayThroughClosed()
{
    Check(ClickRoutes("ui: tab 'Trade Routes'"), "map: back to Trade Routes, for a way the map would not find");
    TypeOver("ui: 'Credits' box", "1");  // enough for nothing, and then the tab offers to start anywhere
    const bool anywhere = ClickRoutes("ui: 'Look anywhere' button") && RouteSettings("from -1");
    TypeOver("ui: 'Credits' box", "12345");
    const char* const avoidLocked = "ui: 'Avoid locked gates' box";
    const bool placed = ClickRoutes(avoidLocked);
    Check(anywhere && placed && RouteSettings("avoid locked 0"), "map: routes may start anywhere and use closed connections (%s)", LogLastLine("ui: trade routes: ").c_str());
    Check(ClickRoutes("ui: route row 1") && ClickRoutes("ui: route button 'map'"), "map: the first of those routes is brought here");
    const std::string here = LogLastWord("ui: map: route: ", '\r');
    Check(here.find("Gold, Planet Alpha (Alpha) to Delta Base (Delta), 2 jumps: Alpha > Gamma > Delta (through a closed connection)") == 0 &&
              WayIn(here) == WayIn(LogLastWord("ui: route says: Profit ", '\r')),
          "map: it goes the way Trade Routes found, not one of its own (%s)", here.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2m-map-through-closed.png");
    float markX = 0, markY = 0;
    const bool marked = LogLastPoint("ui: map: closed: 'Alpha' to 'Gamma', mark centre at ", &markX, &markY);
    const int looks = marked ? LookForTheClosedMark(&shot, markX, markY) : 0;
    Say("note  the mark of the closed connection: looked %d times", looks);
    Check(marked && PixelIs(shot, markX, markY, kMapBad), "map: the mark of the closed connection is on the route, not under it (0x%06lX at %.0f, %.0f)",
          PixelAt(shot, markX, markY), markX, markY);
    // And everything back to what it was.
    ClickRoutes("ui: tab 'Trade Routes'");
    if (placed)
        ClickRoutes(avoidLocked);
    const bool back = ClickRoutes("ui: 'My ship' button") && RouteSettings("avoid locked 1, from 1,") && ClickRoutes("ui: route row 1") && ClickRoutes("ui: route button 'map'");
    Check(back, "map: the settings are put back (%s)", LogLastLine("ui: trade routes: ").c_str());
}

// A name is its own system's to point at and to press, all of it, also where it comes close to the
// dot of another one. Starts and ends with the Map up.
void CheckWhoseNameItIs()
{
    struct Name {
        std::string system;
        float x, y, left, top, right, bottom;
    };
    std::vector<Name> names;
    std::string text = LogSince("ui: map: laid out ");
    text.resize(std::min(text.size(), text.find("ui: map: drawn with ")));  // where that report ends
    const std::string start = "ui: map: '";
    for (size_t at = text.find(start); at != std::string::npos; at = text.find(start, at + 1)) {
        const size_t from = at + start.size(), to = text.find("' centre at ", from);
        Name name;
        if (to == std::string::npos ||
            sscanf(text.c_str() + to, "' centre at %f, %f; name at %f, %f to %f, %f", &name.x, &name.y, &name.left, &name.top, &name.right, &name.bottom) != 6)
            continue;
        name.system = text.substr(from, to - from);
        names.push_back(name);
    }

    int asked = 0, wrong = 0;
    std::string firstWrong, pressed;
    float nearest = 1e9f, pressX = 0, pressY = 0;  // the part of a name that is nearest to somebody else's dot
    for (const Name& name : names) {
        const float middle = static_cast<float>(static_cast<int>((name.left + name.right) * 0.5f)), across[] = {name.left + 2.0f, middle, name.right - 3.0f};
        const float down[] = {name.top + 2.0f, name.bottom - 3.0f};
        for (int i = 0; i < 6; ++i) {
            const float x = across[i % 3], y = down[i / 3];
            RestOnTheMap(x, y, name.system);
            const std::string said = LogLastWord("ui: map: pointing at '", '\'');
            ++asked;
            if (said != name.system && wrong++ == 0)
                firstWrong = ": on '" + name.system + "' it is '" + said + "'";
            for (const Name& other : names) {
                const float away = std::max(std::abs(other.x - x), std::abs(other.y - y));
                if (&other != &name && away < nearest) {
                    nearest = away;
                    pressX = x;
                    pressY = y;
                    pressed = name.system;
                }
            }
        }
    }
    Check(asked > 0 && wrong == 0, "map: every part of a name points at the system it names (%d of %d do not%s)", wrong, asked, firstWrong.c_str());
    const std::string says = "ui: map: '" + pressed + "' pressed";
    const int before = LogCount(says.c_str());
    MovePointerTo(pressX, pressY);
    ClickPolled();
    RenderFrames(3);
    Check(LogCount(says.c_str()) == before + 1 && ClickRoutes("ui: tab 'Map'"), "map: the part of '%s' that is %.0f pixels from another system is pressed as that name", pressed.c_str(), nearest);
}

void CheckTheMap(const Run& run)
{
    const bool ownSaves = !run.saveFrom.empty();
    CheckTheHandOver();
    if (run.miniData && run.everything)
        CheckTheWayThroughClosed();
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));  // off the map
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2m-map.png");
    CheckThePicture(run, shot);

    // What is on it.
    const std::string counts = LogSince("ui: map: laid out ");
    if (run.miniData)
        Check(counts.find(ownSaves ? "ui: map: 4 systems lit, 0 faint; 3 connections: 2 gates, 1 holes, 0 others; 0 closed"
                                   : "ui: map: 4 systems lit, 0 faint; 4 connections: 2 gates, 2 holes, 0 others; 1 closed") != std::string::npos &&
                  counts.find("ui: map: 1 systems left out, as on the game's own map") != std::string::npos,
              "map: %s", ownSaves ? "the four systems known are lit, the fifth is not there, and only the known connections are drawn"
                                  : "with everything shown four systems are lit, with all the connections between them; the one the game never shows is not there");
    int lit = 0, faint = 0, lines = 0;
    const size_t at = counts.find("ui: map: ", 10);
    const bool counted = at != std::string::npos && sscanf(counts.c_str() + at, "ui: map: %d systems lit, %d faint; %d connections", &lit, &faint, &lines) == 3;
    if (!run.miniData) {
        // Six of the install's 53 are never on the game's own map. The player may have been to some of them.
        int left = 0;
        const size_t leftAt = counts.find(" systems left out, as on the game's own map");
        if (leftAt != std::string::npos)
            sscanf(counts.c_str() + counts.rfind(": ", leftAt), ": %d", &left);
        Check(counted && lit + faint + left == 53 && left <= 6 && lines > 0 && (run.everything ? left == 6 && faint == 0 && lines > 90 : lit > 0 && faint > 0),
              "map: the install's 53 systems are placed, but for those the game's own map never shows (%d lit, %d faint, %d left out, %d connections)", lit, faint, left, lines);
    }
    int placed = 0, clashes = 0;
    CountMapNames(&placed, &clashes);
    Check(clashes == 0 && (run.miniData ? placed == lit : placed > 0), "map: %d of %d names are placed, none on another one or outside the map (%d clashes)",
          placed, lit, clashes);

    // Where the pilot is. On a real install the made-up save's system does not exist.
    float x = 0, y = 0, radius = 0;
    if (run.miniData) {
        const char* const where = ownSaves ? "Delta" : "Beta";
        const std::string marker = std::string("ui: map: the pilot is in '") + where + "', ring centre at ";
        const bool there = LogLastPoint(marker.c_str(), &x, &y) && sscanf(LogLastWord(marker.c_str(), '\n').c_str(), "%f, %f, radius %f", &x, &y, &radius) == 3;
        float nodeX = 0, nodeY = 0;
        const bool node = LogLastPoint((std::string("ui: map: '") + where + "' centre at ").c_str(), &nodeX, &nodeY);
        // Not to the shade: on the game's graphics stack ReShade sharpens thin bright lines.
        const bool ring = there && std::max(ChannelDiff(PixelAt(shot, x, y - radius), kMapAccent), ChannelDiff(PixelAt(shot, x, y + radius), kMapAccent)) <= 40;
        Check(ring && node && x == nodeX && y == nodeY,
              "map: a ring in the accent colour is drawn around the pilot's system, %s (0x%06lX at %.0f, %.0f)", where, PixelAt(shot, x, y - radius), x, y - radius);
        // One that is neither the pilot's nor on the route: those are in the accent colour.
        const std::string way = " > " + WayIn(LogLastWord("ui: map: route: ", '\r')) + " > ";
        std::string plain;
        for (const char* const name : {"Alpha", "Beta", "Gamma", "Delta"})
            if (plain.empty() && way.find(std::string(" > ") + name + " > ") == std::string::npos && std::string(name) != where)
                plain = name;
        const bool found = !plain.empty() && LogLastPoint(("ui: map: '" + plain + "' centre at ").c_str(), &x, &y);
        Check(found && PixelIs(shot, x, y, kMapText), "map: a system that is lit has a bright dot (%s, 0x%06lX)", plain.c_str(), PixelAt(shot, x, y));
    } else if (!run.everything) {
        Check(counts.find("ui: map: the pilot is in '") != std::string::npos, "map: the pilot's system is marked");
    } else {
        Check(counts.find("ui: map: the pilot is somewhere else") != std::string::npos, "map: a save that names a system the install does not have marks none");
    }

    // The jump hole from Alpha to Gamma is closed to the pilot, but only shows where it is known.
    if (run.miniData && !ownSaves) {
        const bool marked = LogLastPoint("ui: map: closed: 'Alpha' to 'Gamma', mark centre at ", &x, &y);
        if (marked)
            LookForTheClosedMark(&shot, x, y);
        Check(marked && PixelIs(shot, x, y, kMapBad), "map: the closed connection has a mark in the colour of what is forbidden (0x%06lX at %.0f, %.0f)",
              PixelAt(shot, x, y), x, y);
    }

    // The route the ini names, in place of the one picked.
    const size_t before = LogEnd();
    PostKey(VK_F9);
    Check(WaitForLog("self-test: a route for the map: ", 10), "map: F9 puts the test's own route in place of the one picked");
    RenderFrames(4);
    Check(LogHasSince(before, "ui: map: route: "), "map: and the map is laid out for it");
    Capture(&shot);
    SavePng(shot, L"2m-map-route.png");
    const std::string route = LogLastWord("ui: map: route: ", '\r');
    if (run.miniData) {
        Check(route == "Gold, Planet Alpha (Alpha) to Delta Base (Delta), 3 jumps: Alpha > Beta > Gamma > Delta", "map: its way is found, around the closed connection (%s)",
              route.c_str());
        int named = 0, onOthers = 0;
        CountMapNames(&named, &onOthers);
        Check(named == 4 && onOthers == 0, "map: every system it leads through still has its name (%d of 4, %d clashes)", named, onOthers);
    } else {
        int steps = 0;
        for (size_t step = route.find(" > "); step != std::string::npos; step = route.find(" > ", step + 1))
            ++steps;
        Check(route.find("Gold, Planet Manhattan (New York) to ") == 0 && steps > 0 && route.find(", " + std::to_string(steps) + " jump") != std::string::npos,
              "map: its way is found on the install's map (%s)", route.c_str());
    }
    // Counted, not looked at in one place: on a full map a letter of some name can touch it.
    const bool leg = LogLastPoint("ui: map: route's first leg centre at ", &x, &y);
    const int drawn = leg ? PixelsOf(shot, x, y, 12.0f, 12.0f, kMapAccent) : 0;
    Check(drawn >= 12, "map: the way is drawn in the accent colour, over everything but letters (%d pixels of it around %.0f, %.0f)", drawn, x, y);
    const MapSquare square = LastMapSquare();
    const float beside = (square.right + static_cast<float>(InsideTheWindow().right)) * 0.5f, high = (square.bottom - square.top) * 0.2f;
    const int spelled = PixelsOf(shot, beside, square.top + high * 0.5f, static_cast<float>(InsideTheWindow().right) - square.right - 8.0f, high, kMapAccent);
    Check(square.there && spelled >= 5, "map: the route is spelled out beside the map (%d pixels of what it carries)", spelled);

    CheckWhoseNameItIs();

    // Pointing at a system, then pressing it.
    const std::string system = run.miniData ? "Alpha" : "New York";
    const size_t off = LogEnd();
    if (LogLastPoint(("ui: map: '" + system + "' centre at ").c_str(), &x, &y))
        RestOnTheMap(x, y, system);
    if (run.miniData)
        Check(LogHasSince(off, "ui: map: pointing at 'Alpha': 1 bases; flying there: 2 lawful, 1 unlawful, 0 others"), "map: pointing at a system says what is there and who flies there");
    else
        Check(LogHasSince(off, "ui: map: pointing at 'New York': "), "map: pointing at a system says what is there and who flies there");
    if (run.miniData)
        Check(LogLastLine("ui: map: the last thing said of it: ") == "Click to see its bases in Stations.", "map: and that a click shows its bases (%s)",
              LogLastLine("ui: map: the last thing said of it: ").c_str());
    Capture(&shot);
    SavePng(shot, L"2m-map-pointing.png");
    float left = 0, top = 0, right = 0, bottom = 0;
    const std::string where = LogLastWord(("ui: map: beside the map: '" + system + "' at ").c_str(), '\r');
    const bool shown = sscanf(where.c_str(), "%f, %f to %f, %f", &left, &top, &right, &bottom) == 4;
    const int bright = shown ? PixelsOf(shot, (left + right) * 0.5f, (top + bottom) * 0.5f, right - left, bottom - top, kMapBright) : 0;
    Check(shown && left >= square.right && bright >= 5, "map: and it is said beside the map (%d pixels of the system's name)", bright);
    if (run.miniData)
        CheckTheColumnsNames();
    const int shows = LogCount("ui: showing tab 'Stations'");
    const size_t pointed = LogEnd();
    ClickPolled();
    RenderFrames(3);
    Check(LogHasSince(pointed, ("ui: map: '" + system + "' pressed").c_str()) && LogCount("ui: showing tab 'Stations'") == shows + 1 &&
              LogHasSince(pointed, ("ui: station tab: asked to list system '" + system + "'").c_str()),
          "map: pressing a system lists its bases in Stations");
}

// A pilot who has been to the system that the game's own map never shows. Starts and ends with the
// Map up and log-last.fl read.
void CheckTheHiddenSystem(const Run& run)
{
    Check(GameSaves(run, MadeUpSave(run, L"log-epsilon.fl")), "map: the test wrote the save of a pilot who has been to Epsilon");
    const std::string counts = LogSince("ui: map: laid out ");
    float x = 0, y = 0;
    const bool there = counts.find("ui: map: 5 systems lit, 0 faint; ") != std::string::npos && counts.find("systems left out") == std::string::npos &&
                       counts.find("ui: map: 'Epsilon' centre at ") != std::string::npos && LogLastPoint("ui: map: 'Epsilon' centre at ", &x, &y);
    Check(there, "map: a system the game's own map never shows is there for a pilot who has been to it");
    const size_t off = LogEnd();
    if (there)
        RestOnTheMap(x, y, "Epsilon");
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2o-map-hidden-system.png");
    Check(there && LogHasSince(off, "ui: map: pointing at 'Epsilon': 0 bases; ") && LogHasSince(off, "ui: map: the last thing said of it: ") &&
              LogLastLine("ui: map: the last thing said of it: ").find("Press") == std::string::npos,
          "map: it has no base, and nobody is asked to press for its bases (%s)", LogLastLine("ui: map: the last thing said of it: ").c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    GameSaves(run, MadeUpSave(run, L"log-last.fl"));
}

// Every point of the chart tells of its own save: what was flown and done by then, also where the game has
// written over the file since, and however many of them were AutoSave.fl. The newest is log-last.fl.
void CheckTheChartsSaves(const Run& run)
{
    const int points = LogLastNumber("ui: log: chart: ");
    const std::vector<std::string> said = PointAtTheChart(points);
    std::string which;
    int whole = 0, autosaves = 0;
    std::set<std::string> different;
    for (const std::string& one : said) {
        int kills = 0, missions = 0;
        const size_t ship = one.find(", Test Fighter, ");
        whole += ship != std::string::npos && sscanf(one.c_str() + ship, ", Test Fighter, %d kill%*[s], %d mission", &kills, &missions) == 2;
        autosaves += one.find("'AutoSave.fl', ") == 0;
        different.insert(one);
        which += (which.empty() ? "" : " / ") + one;
    }
    Check(!run.miniData || (!said.empty() && said.front() == "'AutoSave.fl', 5 h 10 min, level 5, 25,800 credits, Planet Alpha (Alpha), Test Fighter, 15 kills, 4 missions; the newest"),
          "log: the chart's newest point is the save just written (%s)", said.empty() ? "" : said.front().c_str());
    // Points right above each other (saves made at the same time) are told apart by their height, which this does not try.
    Check(said.size() >= 3 && different.size() == said.size() && (!run.miniData || whole == static_cast<int>(said.size())) && said.back().find("15 min, level 0, 500 credits, ") != std::string::npos,
          "log: every point tells of its own ship, kills and missions, back to the first save (%d of %d points: %s)", static_cast<int>(said.size()), points, which.c_str());
    if (run.miniData && run.remember)
        Check(autosaves >= 2, "log: also those of an AutoSave.fl that has been written over since (%d of them)", autosaves);
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
}

// They stand in one line at the right of the page's two views, all of them, and clear of the views.
void CheckTheLineOfTotals(const Image& shot)
{
    const std::string said = LogLastLine("ui: log: line of totals: ");
    int shown = 0, all = 0;
    float from = 0, to = 0, middle = 0, views = 0, x = 0, y = 0;
    const bool read = sscanf(said.c_str(), "%d of %d shown, from %f to %f at %f, the views end at %f", &shown, &all, &from, &to, &middle, &views) == 6;
    const bool flights = LogLastPoint("ui: log: view 'Flights' centre at ", &x, &y);
    Check(read && all >= 3 && shown == all, "log: every total is there (%s)", said.c_str());
    Check(read && flights && std::abs(y - middle) <= 3.0f && from >= views + 10.0f && to <= static_cast<float>(InsideTheWindow().right),
          "log: they are in the row of the page's views, and clear of them (that row is at %.0f)", y);
    const int figures = read ? PixelsOf(shot, (from + to) * 0.5f, middle, to - from, 14.0f, kMapBright) : 0;
    Check(figures > 20, "log: and drawn there (%d pixels of the figures)", figures);
}

// The Log page's totals and its chart, and that all of it follows the game when it saves. The flights and
// the ledger have checks of their own in check_history.h.
void CheckTheLog(const Run& run)
{
    const bool ownSaves = !run.saveFrom.empty(), madeUp = ownSaves || run.everything;
    Check(ClickLogged("ui: tab 'Log'"), "log: the tab comes up again");
    RenderFrames(4);
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));  // off the rows
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2n-log.png");

    std::string now = LogSince("ui: log: totals: ");
    if (madeUp && run.miniData)
        // The fifth system is not on the game's own map, and nothing in space leads into the fourth base: it only
        // counts for the pilot who has been there.
        Check(now.find(ownSaves ? "ui: log: totals: 4 h 33 min, 14 kills, 3 missions; visited 4 of 4 systems, 4 of 4 bases\r"
                                : "ui: log: totals: 4 h 05 min, 12 kills, 3 missions; visited 2 of 4 systems, 2 of 3 bases\r") == 0,
              "log: the totals are those of the newest save (%s)", LogLastLine("ui: log: totals: ").c_str());
    else
        Check(!now.empty(), "log: the totals are shown");
    if (madeUp) {
        // What there is to visit is what the Map has.
        int been = -1, systems = -1, landed = -1, bases = -1, lit = 0, faint = 0;
        const size_t visited = now.find("; visited ");
        const std::string log = ReadLog(), laid = log.substr(std::min(log.size(), log.rfind("ui: map: laid out ")));
        const size_t counts = laid.find("ui: map: ", 10);
        const bool read = visited != std::string::npos && sscanf(now.c_str() + visited, "; visited %d of %d systems, %d of %d bases", &been, &systems, &landed, &bases) == 4 &&
                          counts != std::string::npos && sscanf(laid.c_str() + counts, "ui: map: %d systems lit, %d faint", &lit, &faint) == 2;
        Check(read && systems == lit + faint && been <= systems && landed <= bases && (run.miniData || bases <= 194),
              "log: the systems there are to visit are those the Map has (visited %d of %d, %d on the Map; %d of %d bases)", been, systems, lit + faint, landed, bases);
    }
    CheckTheLineOfTotals(shot);

    // The chart is on the ledger, the page's other view. It has a point for every save that was not gone back on.
    Check(ClickLogged("ui: log: view 'Ledger'") && WaitForLog("ui: log: shows the ledger", 10), "log: a click brings up the ledger");
    RenderFrames(4);
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Capture(&shot);
    SavePng(shot, L"2n-log-ledger.png");
    now = LogSince("ui: log: chart: ");
    float x = 0, y = 0;
    int flights = 0, along = 0;
    sscanf(LogLastWord("data: history: ", '\r').c_str(), "%d flight%*[s] along %d of ", &flights, &along);
    const int points = LogLastNumber("ui: log: chart: ");
    Check(points > 0 && points == along, "log: the chart has a point for every save along the career (%d)", points);
    if (madeUp && run.ExactHistory())  // 12,345 credits
        Check(now.find("ui: log: chart: 3 points, 0 to 4 h ") == 0 && now.find(", 0 to 15,000 credits, level went up 2 times") != std::string::npos,
              "log: the chart's axes fit the saves, and it shows where the level went up (%s)", LogLastLine("ui: log: chart: ").c_str());
    const bool drawn = LogLastPoint("ui: log: chart's newest point centre at ", &x, &y);
    Check(drawn && PixelIs(shot, x, y, kMapAccent),
          "log: the chart is drawn, its newest point in the accent colour (0x%06lX at %.0f, %.0f)", PixelAt(shot, x, y), x, y);
    // Pointed at, the dot says what is in that save.
    MovePointerTo(x, y);
    RenderFrames(3);
    Capture(&shot);
    SavePng(shot, L"2n-log-ledger-point.png");
    const std::string point = LogLastLine("ui: log: chart: pointing at ");
    Check(point.find("; the newest") != std::string::npos && (!madeUp || !run.miniData || point.find("'AutoSave.fl', ") == 0),
          "log: the chart tells of the save that is pointed at (%s)", point.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));

    if (ownSaves) {
        const int histories = LogCount("; made of the save games in "), charts = LogCount("ui: log: chart: ");
        // The game saves once more, with this page on screen: level 5, richer, docked at Planet Alpha.
        std::wstring last = run.saveFrom;
        last.replace(last.find_last_of(L'\\') + 1, std::wstring::npos, L"log-last.fl");
        Check(CopyBytes(last, run.saveTo), "log: the test wrote a newer save game");
        if (run.ExactHistory()) {
            Check(WaitForLogSeconds(", 0 to 30,000 credits, level went up 2 times", 15), "log: the chart follows the newer save without being touched");
        } else {
            // How many points there are now depends on what was written over before; the newest is this save.
            // The totals follow with the pilot, the chart with the history, which comes a moment later.
            const auto follows = [histories, charts] {
                return LogCount("; made of the save games in ") > histories && LogCount("ui: log: chart: ") > charts && LogLastNumber("ui: log: chart: ") == LastHistory().along &&
                       LogLastLine("ui: log: chart: ").find(", 0 to 30,000 credits, ") != std::string::npos;
            };
            const ULONGLONG started = GetTickCount64();
            while (!follows() && GetTickCount64() - started < 15000)
                RenderFrame();
            const bool followed = follows();
            const History history = LastHistory();
            Check(followed, "log: the chart follows the newer save without being touched (%s; %s)", LogLastLine("ui: log: chart: ").c_str(), history.said.c_str());
        }
        RenderFrames(3);
        now = LogSince("ui: log: totals: ");
        Check(now.find("ui: log: totals: 5 h 10 min, 15 kills, 4 missions; ") == 0, "log: so do the totals");
        Capture(&shot);
        SavePng(shot, L"2n-log-after-saving.png");
        CheckTheChartsSaves(run);
    }
    Check(ClickLogged("ui: log: view 'Flights'") && WaitForLog("ui: log: shows the flights", 10), "log: a click brings the flights back");
    RenderFrames(4);
    if (!ownSaves)
        return;
    // (Where the last flight began depends on what was written over before. It ends where this save was made.)
    Check(run.ExactHistory() ? LogLastLine("ui: log: flight 1: ").find("Planet Alpha and back | 2026-12-25 22:15 | 3 h 40 min | ") == 0
                             : LogLastLine("ui: log: flight 1: ").find("Planet Alpha") != std::string::npos && LogLastLine("ui: log: flight 1: ").find(" | 2026-12-25 22:15 | ") != std::string::npos,
          "log: and so has the timeline followed (%s)", LogLastLine("ui: log: flight 1: ").c_str());

    Check(ClickLogged("ui: tab 'Map'") && WaitForLog("ui: map: the pilot is in 'Alpha', ring centre at ", 10), "map: the marker has moved with the pilot");
    RenderFrames(3);
    Capture(&shot);
    SavePng(shot, L"2n-map-after-saving.png");
    CheckTheHiddenSystem(run);
}

void CheckMapAndLog(const Run& run)
{
    CheckTheMap(run);
    CheckTheLog(run);
}
