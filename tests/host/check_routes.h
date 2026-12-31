// Overlay test: the Trade Routes tab knowing the pilot (start, hold, credits, hostile bases, cargo someone scans for).
// Included by host.cpp inside its unnamed namespace, after the helpers (Check, ClickLogged,
// WaitForLog, LogHas, LogLastNumber, LogLastPoint, MovePointerTo, RenderFrames, Capture, SavePng,
// PixelAt, ...) and called at the end of WalkTheTabs with the window open. See check_pilot.h for
// what the made-up save games say about the pilot at that point.
//
// OpenOnTheRoutes is the other half: WalkTheTabs calls it when the window has just opened on this
// tab, before anything has been clicked and before the newer save game is written.

// The text between the last occurrence of `before` in the log and the end of that line.
std::string LogLastLine(const char* before)
{
    return LogLastWord(before, '\r');
}

// How long the log is by now, and whether something has been written to it since it was that long. For
// lines that can come more than once: an earlier one must not stand in for the one a step should bring.
size_t LogEnd()
{
    return ReadLog().size();
}
bool LogHasSince(size_t end, const char* needle)
{
    const std::string text = ReadLog();
    return end <= text.size() && text.find(needle, end) != std::string::npos;
}

// Whether the newest "ui: trade routes: ..." line has this among its settings, such as "credits 500,".
bool RouteSettings(const char* what)
{
    return LogLastLine("ui: trade routes: ").find(what) != std::string::npos;
}

// Clicks a control and waits until the tab has been laid out again (it then logs where things are).
bool ClickRoutes(const char* what)
{
    const bool clicked = ClickLogged(what);
    RenderFrames(4);
    return clicked;
}

// What the plugin said last about the widths of a table's columns: "7 of 10 columns in 704 pixels, ...". Only
// what it said since the log was `since` long.
std::string LastColumns(const std::string& table, size_t since = 0)
{
    const std::string log = ReadLog();
    for (size_t at = log.rfind(" columns in "); at != std::string::npos && at > since; at = log.rfind(" columns in ", at - 1)) {
        const size_t line = log.rfind("ui: ", at), from = log.rfind(": ", at) + 2;
        if (line != std::string::npos && log.compare(line, table.size(), table) == 0)
            return log.substr(from, log.find('\r', at) - from);
    }
    return std::string();
}

// A table of another page: the names in it are whole. Not every page has every table: whether this one has is in
// the line it wrote about what is on it.
void CheckNoNameIsCut(const char* where, const std::string& table)
{
    const std::string log = ReadLog();
    const bool goods = table == "ui: ships" || table == "ui: equipment";
    const size_t market = log.rfind(" market lines ("), sold = log.rfind(": sold at "), page = goods ? market : sold;
    int ships = 0, equipment = 0, sellers = 0, buyers = 0;
    const bool read = page != std::string::npos && (goods ? sscanf(log.c_str() + page, " market lines (%*d commodities, %d ships, %d equipment)", &ships, &equipment) == 2
                                                          : sscanf(log.c_str() + page, ": sold at %d bases, only bought at %d", &sellers, &buyers) == 2);
    const int rows = table == "ui: ships" ? ships : table == "ui: equipment" ? equipment : table == "ui: sellers" ? sellers : buyers;
    const std::string said = read ? LastColumns(table, page) : std::string();
    if (read && rows == 0)
        Check(said.empty(), "%s: with nothing to put into it there is no table (%s)", where, said.c_str());
    else
        Check(said.find(", 0 of them cut; ") != std::string::npos, "%s: every column is as wide as the widest of the %d things in it (%s)", where, rows, said.c_str());
}

// What the plugin said last about the columns of the table on Trade Routes.
struct RouteColumns {
    bool read = false;
    int there = 0, all = 0, cut = 0;
    float wide = 0.0f;                    // the whole table
    float room = 0.0f, between = 0.0f;    // from the first column's content to the last one's, and from each to the next
    std::map<std::string, float> needs;   // of every column, whether it is there or not
    std::vector<std::string> gone;        // in the order they stand in
    std::string cutNames;                 // the columns that are narrower than what is in them
    bool shortNames = false;              // the bases stand there without their systems
};
RouteColumns ColumnsOnRoutes()
{
    RouteColumns columns;
    const std::string log = ReadLog(), said = LastColumns("ui: routes");
    columns.read = sscanf(said.c_str(), "%d of %d columns in %f pixels, %d of them cut", &columns.there, &columns.all, &columns.wide, &columns.cut) == 4;
    const size_t last = log.rfind(said), first = log.rfind(": column 'Commodity' from ", last);
    if (!columns.read || first == std::string::npos)
        return RouteColumns();
    const size_t line = log.rfind("ui: routes", first);
    columns.shortNames = log.substr(line, first - line).find("without their systems") != std::string::npos;
    float begins = 0.0f, before = 0.0f;
    for (size_t at = first; at < last; at = log.find(": column '", at + 1)) {
        const size_t name = at + 10, end = log.find("' ", name);
        const std::string column = log.substr(name, end - name), what = log.substr(end + 2, log.find('\r', end) - end - 2);
        float from = 0.0f, to = 0.0f, has = 0.0f, needs = 0.0f;
        if (sscanf(what.c_str(), "from %f to %f: %f, and needs %f", &from, &to, &has, &needs) == 4) {
            if (columns.needs.empty())
                begins = from;
            else if (columns.between == 0.0f)
                columns.between = from - before;
            before = to;
            if (what.find(": cut") != std::string::npos)
                columns.cutNames += (columns.cutNames.empty() ? "" : ", ") + column;
        } else if (sscanf(what.c_str(), "left out, needs %f", &needs) == 1) {
            columns.gone.push_back(column);
        } else {
            return RouteColumns();
        }
        columns.needs[column] = needs;
    }
    columns.room = before - begins;
    columns.read = static_cast<int>(columns.needs.size()) == columns.all && static_cast<int>(columns.gone.size()) == columns.all - columns.there;
    return columns;
}

// Names that their cell is too narrow for, of the rows in sight: each has to end in dots, which are all there is at its right
// end and stand at the foot of the line; and with the pointer on its row it is there in full.
void CheckTheDots(const char* where)
{
    const std::string log = ReadLog(), marker = "ui: routes: too long for '";
    const size_t last = log.rfind(" columns in ");
    std::vector<std::array<float, 3>> places;  // the right edge, the top and the foot of the line
    std::vector<std::string> names;
    for (size_t at = last == std::string::npos ? last : log.find(marker, last); at != std::string::npos; at = log.find(marker, at + 1)) {
        const size_t what = log.find("': ", at), name = what == std::string::npos ? what : log.find(": ", what + 3);
        std::array<float, 3> place{};
        if (name != std::string::npos && sscanf(log.c_str() + what, "': up to %f, from %f to %f", &place[0], &place[1], &place[2]) == 3) {
            places.push_back(place);
            names.push_back(log.substr(name + 2, log.find('\r', name) - name - 2));
        }
    }
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    int without = 0;
    std::string first;
    for (size_t i = 0; i < places.size(); ++i) {
        const float edge = places[i][0], top = places[i][1], foot = places[i][2];
        const float tall = foot - top;
        const auto lit = [&](int x, int y) {
            const DWORD pixel = x >= 0 && y >= 0 && x < shot.width && y < shot.height ? shot.At(x, y) : 0;
            return std::max({(pixel >> 16) & 0xFF, (pixel >> 8) & 0xFF, pixel & 0xFF}) > 0x70;
        };
        // From the edge to the left: the first column of pixels with something in it, and what is in the width of two dots there.
        int end = static_cast<int>(edge);
        const auto any = [&](int x) {
            for (int y = static_cast<int>(top); y < static_cast<int>(foot); ++y)
                if (lit(x, y))
                    return true;
            return false;
        };
        while (end > static_cast<int>(edge - tall) && !any(end))
            --end;
        int high = static_cast<int>(foot), low = 0;
        for (int x = end - static_cast<int>(tall * 0.22f); x <= end; ++x)
            for (int y = static_cast<int>(top); y < static_cast<int>(foot); ++y)
                if (lit(x, y)) {
                    high = std::min(high, y);
                    low = std::max(low, y);
                }
        const bool dots = end > static_cast<int>(edge - tall) && static_cast<float>(high) > top + tall * 0.5f && low - high < std::max(3.0f, tall * 0.2f);
        if (!dots && ++without == 1)
            first = "; not so: " + names[i] + " at " + std::to_string(end) + ", " + std::to_string(high) + " to " + std::to_string(low);
    }
    Check(!places.empty() && without == 0, "%s: each of the %d names in sight that are cut ends in dots%s", where, static_cast<int>(places.size()), first.c_str());

    // One row for each: the pointer goes to where the row's name is cut.
    int asked = 0, whole = 0;
    std::string missing;
    for (size_t i = 0; i < places.size() && asked < 3; i += std::max<size_t>(1, places.size() / 3), ++asked) {
        const size_t before = ReadLog().size();
        MovePointerTo(places[i][0] - 12.0f, (places[i][1] + places[i][2]) * 0.5f);
        RenderFor(500);
        const std::string since = ReadLog().substr(before);
        const size_t row = since.rfind("ui: route listed pointed at | ");
        const size_t says = row == std::string::npos ? row : since.find("ui: route tooltip says: ", row);
        if (says != std::string::npos && since.find(names[i], says) != std::string::npos)
            ++whole;
        else
            missing = "; not so: " + names[i];
    }
    Check(asked > 0 && whole == asked, "%s: and the pointer has it whole (%d of %d%s)", where, whole, asked, missing.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
}

// The table on screen, sorted by the profit. In the window as it opens at 1920 by 1080 and above, all of it is there and nothing
// is cut, whatever is shown. In a smaller one nothing is cut, nor a column's own name, for as long as there is a column that
// can go: numbers that the pointer has too, in this order. And none of those goes while there is room for it. Where the names
// alone are too long (round trips with the whole game shown at 800 by 600), they end in dots.
void CheckTheColumns(const char* where)
{
    static const std::vector<std::vector<std::string>> kGo = {{"Price", "Price "}, {"Units"}, {"Jumps"}, {"Per jump"}};
    const RouteColumns columns = ColumnsOnRoutes();
    const std::string said = LastColumns("ui: routes");
    // How many of those steps have been taken; -1: something else is left out.
    int steps = 0;
    std::vector<std::string> expected;
    while (columns.gone != expected && steps < static_cast<int>(kGo.size())) {
        expected.insert(expected.end(), kGo[static_cast<size_t>(steps)].begin(), kGo[static_cast<size_t>(steps)].end());
        ++steps;
    }
    if (columns.gone != expected)
        steps = -1;
    if (g_width >= 1920 && g_height >= 1080)
        Check(columns.read && columns.there == columns.all && columns.cut == 0, "%s: on a screen of this size every column is there, and whole (%s)", where, said.c_str());
    const bool names = columns.cutNames.find("Scan") == std::string::npos && columns.cutNames.find("Profit") == std::string::npos;
    Check(columns.read && (columns.cut == 0 || (names && columns.shortNames && steps == static_cast<int>(kGo.size()))),
          "%s: every column is as wide as the widest thing in it, or nothing is there any more that could go for the names (%s)", where, said.c_str());

    // With the last of them back, it would be too wide.
    float would = -columns.between;
    if (steps > 0) {
        const std::vector<std::string>& back = kGo[static_cast<size_t>(steps - 1)];
        for (const auto& [name, needs] : columns.needs)
            if (std::find(columns.gone.begin(), columns.gone.end(), name) == columns.gone.end() || std::find(back.begin(), back.end(), name) != back.end())
                would += needs + 1.0f + columns.between;
    }
    Check(columns.read && steps >= 0 && (steps == 0 || would > columns.room - 2.0f),
          "%s: only what there is no room for is left out, the prices first (%s: with %s it would take %.0f of %.0f pixels)", where, said.c_str(),
          steps > 0 ? kGo[static_cast<size_t>(steps - 1)][0].c_str() : "nothing more", steps > 0 ? would : 0.0f, columns.room);

    // The names of the goods and of both ends are always there, and what the trip brings.
    std::string missing;
    for (const char* const name : {"Commodity", "Scan", "Buy at", "Sell at", "Profit"})
        if (columns.needs.count(name) == 0 || std::find(columns.gone.begin(), columns.gone.end(), name) != columns.gone.end())
            missing += std::string(missing.empty() ? "" : ", ") + name;
    Check(missing.empty(), "%s: the names, the mark of who scans and the profit are there%s%s", where, missing.empty() ? "" : "; not so: ", missing.c_str());
    if (columns.cut > 0)
        CheckTheDots(where);
}

// Clicks a number box, which selects all of it, and types over it.
void TypeOver(const char* box, const char* digits)
{
    Check(ClickRoutes(box), "routes: %s can be found and clicked", box);
    for (const char* digit = digits; *digit != 0; ++digit) {
        PostKey(static_cast<UINT>(*digit));
        RenderFrames(2);
    }
    RenderFrames(4);
}

// How many pixels of a rectangle around (x, y) are, near enough, of this colour: text has some
// that are wholly its own colour, whatever smoothing does to its edges.
int PixelsOf(const Image& image, float x, float y, float width, float height, DWORD rgb)
{
    int count = 0;
    for (int py = static_cast<int>(y - height * 0.5f); py < static_cast<int>(y + height * 0.5f); ++py)
        for (int px = static_cast<int>(x - width * 0.5f); px < static_cast<int>(x + width * 0.5f); ++px)
            if (px >= 0 && py >= 0 && px < image.width && py < image.height && ChannelDiff(image.At(px, py), rgb) <= 40)
                ++count;
    return count;
}

const DWORD kHostileRed = 0xF06054;  // style::Bad
const DWORD kWarningAmber = 0xF0A848;  // style::Warning

// The made-up save game of that name, from where the run's own later one is.
std::wstring MadeUpSave(const Run& run, const wchar_t* name)
{
    return run.saveFrom.substr(0, run.saveFrom.find_last_of(L'\\') + 1) + name;
}

// The game saves: that file is written over the run's save. True once the plugin has read it and
// the window has had time to follow. The plugin leaves a file alone that is less than a second old, as the game may
// still be writing it: WalkTheTabs checks that where it writes the first one. Here, and with the memory off, the file is
// dated a second back, or each of these saves would wait for that, which was a third of the run's time.
bool GameSaves(const Run& run, const std::wstring& file)
{
    const int pilots = LogCount("data: pilot: ");
    if (!CopyBytes(file, run.saveTo) || (!run.remember && !DateBack(run.saveTo, 1100)))
        return false;
    const ULONGLONG started = GetTickCount64();
    while (LogCount("data: pilot: ") == pilots && GetTickCount64() - started < 15000)
        RenderFrame();
    // The history comes after the pilot, a moment later: with the memory on the save is first written into it.
    while (LogCount("; made of the save games in ") < LogCount(" save games read in ") && GetTickCount64() - started < 15000)
        RenderFrame();
    RenderFrames(6);
    return LogCount("data: pilot: ") == pilots + 1;
}

void OpenOnTheRoutes(const Run& run)
{
    RenderFrames(4);
    const std::string settings = LogLastLine("ui: trade routes: ");
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2a-routes-at-first.png");
    if (run.miniData) {
        // Docked at Beta Station in Beta (system 1), with a hold of 35 and 12,345 credits. Planet
        // Alpha is hostile, so nothing leads there; with everything shown there is Delta Base.
        Check(RouteSettings("(hold 35, credits 12345, jumps 0, gates only 0, avoid locked 1, from 1, skip hostile 1)"),
              "routes: the tab starts from the pilot's ship, credits and system (%s)", settings.c_str());
        Check(LogLastNumber("ui: trade routes: ") == (run.everything ? 1 : 0), "routes: hostile Planet Alpha is left out at first (%d left)",
              LogLastNumber("ui: trade routes: "));
        if (!run.everything)
            Check(LogHas("ui: nothing worth carrying starts in Beta") && LogHas("ui: 'Look anywhere' button centre at "),
                  "routes: the tab says that nothing starts here, with a button to look anywhere");
        const int before = LogLastNumber("ui: trade routes: ");
        Check(ClickRoutes("ui: 'Skip hostile bases' box") && RouteSettings("skip hostile 0") && LogLastNumber("ui: trade routes: ") == before + 1,
              "routes: unticking 'Skip hostile bases' brings the route to Planet Alpha back");
        // The last route of the list is the one to Alpha; with only two bases visited it is the first too.
        if (!run.everything) {
            float x = 0, y = 0, width = 0, height = 0;
            const bool placed = sscanf(LogLastLine("ui: first route sells at 'Planet Alpha (Alpha)', hostile, centre at ").c_str(), "%f, %f, %f x %f", &x, &y, &width, &height) == 4;
            Capture(&shot);
            const int red = PixelsOf(shot, x, y, width, height, kHostileRed);
            Check(placed && red >= 10, "routes: Planet Alpha is written in the colour of a hostile base (%d pixels)", red);
        }
    } else {
        // Real data. With the made-up saves the pilot's ship and system are not of that install,
        // so the tab keeps its own hold and looks anywhere; with a real save anything can be.
        Check(settings.find("avoid locked 1") != std::string::npos && settings.find("skip hostile 1") != std::string::npos,
              "routes: with a pilot, their closed gates are avoided and hostile bases skipped (%s)", settings.c_str());
        if (!run.everything && LogLastNumber("ui: trade routes: ") == 0)
            Check(ClickRoutes("ui: 'Look anywhere' button") && RouteSettings("from -1"), "routes: nothing starts where the pilot is; one press looks anywhere");
        if (LogLastNumber("ui: trade routes: ") == 0)
            Check(ClickRoutes("ui: 'Skip hostile bases' box") && RouteSettings("skip hostile 0"), "routes: nothing but hostile bases; they can be let in");
    }
}

// Presses one of the picked route's buttons, sees that the tab it brings up was asked for the right
// thing, and comes back. `asked` is what that tab logs in front of the name it was asked for. The
// log has the picked route as "<good>, <base> to <base>": `before` and `after` are what the name has
// around it there, with a line break standing for the start and the end of the line.
void PressAndReturn(const char* button, const char* tab, const char* asked = nullptr, const char* before = nullptr, const char* after = nullptr)
{
    const std::string shown = std::string("ui: showing tab '") + tab + "'";
    const int shows = LogCount(shown.c_str()), asks = asked != nullptr ? LogCount(asked) : 0;
    const bool pressed = ClickRoutes((std::string("ui: route button '") + button + "'").c_str());
    Check(pressed && LogCount(shown.c_str()) == shows + 1, "routes: the picked route's '%s' button brings up %s", button, tab);
    if (asked != nullptr) {
        const std::string route = LogLastLine("ui: route picked: ");
        std::string name = LogLastLine(asked);
        const bool whole = !name.empty() && name.back() == '\'';  // anything after the name says why it is not shown
        if (whole)
            name.pop_back();
        Check(LogCount(asked) == asks + 1 && whole && ("\n" + route + "\n").find(before + name + after) != std::string::npos,
              "routes: and %s is asked for the route's %s (asked for %s; the route is %s)", tab, button, name.c_str(), route.c_str());
    }
    Check(ClickRoutes("ui: tab 'Trade Routes'"), "routes: back to Trade Routes");
}

// The route on the Map when that last laid itself out, in the words of its report. Empty: none.
std::string RouteOnTheMap()
{
    const std::string log = ReadLog(), marker = "ui: map: route: ";
    const size_t at = log.rfind(marker), none = log.rfind("ui: map: no route picked");
    if (at == std::string::npos || (none != std::string::npos && none > at))
        return std::string();
    return log.substr(at + marker.size(), log.find('\r', at) - at - marker.size());
}

// What the plugin's file says is picked, so that it is picked again when the game is next started: "route", "run"; empty without that
// file. The thread that reads the data writes it, a moment after the press: there is time for it to say what is expected.
std::string KeptInTheFile(const std::string& expected)
{
    const std::wstring file = LogPath().substr(0, LogPath().find_last_of(L'\\')) + L"\\picked-route.txt";
    std::string kept;
    const ULONGLONG started = GetTickCount64();
    do {
        RenderFrame();
        kept.clear();
        if (FILE* const in = _wfopen(file.c_str(), L"rb")) {
            char text[4096] = "";
            fread(text, 1, sizeof(text) - 1, in);
            fclose(in);
            const char* const at = strstr(text, "picked = ");
            kept = at != nullptr ? std::string(at + 9, strcspn(at + 9, "\r\n")) : "(a file that does not say)";
        }
    } while (kept != expected && GetTickCount64() - started < 5000);
    return kept;
}

// A route is picked and then flown: its cargo is paid for, the pilot is in one system after another,
// a gate closes to them and a jump hole opens. All that time it stays on the Map, with what it was
// picked with, by the way there is. Starts on Trade Routes with the run's later save read and all six
// routes listed, starting anywhere; ends the same way, with nothing picked.
void CheckPickWhileItIsFlown(const Run& run)
{
    const char* const dropped = "ui: route dropped";
    const char* const listed = "ui: trade routes: ";
    const std::string drawn = "Gold, Planet Alpha (Alpha) to Gamma Outpost (Gamma), ", byGates = drawn + "2 jumps: Alpha > Beta > Gamma";
    const char* const load = "35 x Gold, Planet Alpha to Gamma Outpost, profit 5,250";
    const auto picture = [](const wchar_t* name) {
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        RenderFrames(3);
        Image shot;
        Capture(&shot);
        SavePng(shot, name);
        return shot;
    };
    const bool clicked = ClickRoutes("ui: route row 2");
    const std::string picked = LogLastLine("ui: route picked: ");
    Check(clicked && picked == "Gold, Planet Alpha to Gamma Outpost" && ClickRoutes("ui: tab 'Map'") && RouteOnTheMap() == byGates,
          "flown: a picked route is on the Map (%s)", RouteOnTheMap().c_str());
    picture(L"2k-map-before-buying.png");
    std::string kept = KeptInTheFile("route");
    Check(kept == "route", "flown: and in the file for the next start of the game (%s)", kept.c_str());

    // 35 gold at 50 each are in the hold, and what is left does not pay for one more.
    const int drops = LogCount(dropped);
    bool read = GameSaves(run, MadeUpSave(run, L"log-40-left.fl"));
    std::string settings = LogLastLine(listed);
    Check(read && settings.find("2 routes (hold 35, credits 40, ") == 0, "flown: the game saves with 40 credits left, and the list has what those buy (%s)", settings.c_str());
    const Image after = picture(L"2k-map-after-buying.png");
    float x = 0, y = 0;
    const bool placed = LogLastPoint("ui: map: route's first leg centre at ", &x, &y);
    const int yellow = placed ? PixelsOf(after, x, y, 12.0f, 12.0f, 0xF5EA52) : 0;  // style::Accent
    Check(LogCount(dropped) == drops && RouteOnTheMap() == byGates && yellow >= 12,
          "flown: the route whose cargo is paid for is still on the Map (dropped %d times; %s; %d pixels of it)", LogCount(dropped) - drops, RouteOnTheMap().c_str(), yellow);
    Check(LogLastLine("ui: route kept: ") == load, "flown: with the units and the profit it was picked with (%s)", LogLastLine("ui: route kept: ").c_str());
    read = GameSaves(run, MadeUpSave(run, L"log-no-money.fl"));
    settings = LogLastLine(listed);
    Check(read && settings.find("0 routes (hold 35, credits 0, ") == 0 && LogCount(dropped) == drops && RouteOnTheMap() == byGates && LogLastLine("ui: route kept: ") == load,
          "flown: so it is when nothing at all is left (%s)", RouteOnTheMap().c_str());

    // Its way is looked for again each time.
    const char* const closed = "ui: route says: It leads through a connection that is closed to you.";
    const int warned = LogCount(closed);
    read = GameSaves(run, MadeUpSave(run, L"log-gate-closed.fl"));
    Check(read && LogCount(dropped) == drops && RouteOnTheMap() == byGates + " (through a closed connection)" && LogCount(closed) == warned + 1,
          "flown: when the only way there closes the route stays, and both tabs say so (%s)", RouteOnTheMap().c_str());
    ClickRoutes("ui: tab 'Trade Routes'");
    picture(L"2k-way-closed.png");
    read = GameSaves(run, MadeUpSave(run, L"log-hole-open.fl"));
    Check(read && LogCount(dropped) == drops && LogLastLine("ui: route says: Profit ") == "5,250 over 1 jump: Alpha > Gamma." && LogLastLine("ui: route kept: ") == load,
          "flown: when a shorter way becomes known the route takes it (%s)", LogLastLine("ui: route says: Profit ").c_str());
    Check(ClickRoutes("ui: tab 'Map'") && RouteOnTheMap() == drawn + "1 jump: Alpha > Gamma", "flown: on the Map too (%s)", RouteOnTheMap().c_str());

    // Another game is loaded, by a pilot who has never been to Gamma.
    Check(GameSaves(run, MadeUpSave(run, L"two-systems.fl")) && LogCount(dropped) == drops + 1 && RouteOnTheMap().empty(),
          "flown: a save that has never been to one of its bases lets go of it");
    kept = KeptInTheFile("");
    Check(kept.empty(), "flown: and the file is gone (%s)", kept.c_str());

    // The start follows the pilot, who takes water from Beta and is in Delta when the game next saves.
    ClickRoutes("ui: tab 'Trade Routes'");
    const bool own = ClickRoutes("ui: 'My ship' button") && RouteSettings("from 1,") && ClickRoutes("ui: route row 1");
    const std::string water = LogLastLine("ui: route picked: ");
    Check(own && water == "Water, Beta Station to Planet Alpha" && ClickRoutes("ui: tab 'Map'"), "flown: a route from where the pilot is, is picked (%s)", water.c_str());
    read = GameSaves(run, run.saveFrom);
    settings = LogLastLine(listed);
    Check(read && settings.find("0 routes (") == 0 && settings.find("from 3,") != std::string::npos && LogCount(dropped) == drops + 1 &&
              RouteOnTheMap() == "Water, Beta Station (Beta) to Planet Alpha (Alpha), 1 jump: Beta > Alpha",
          "flown: it stays on the Map after a save made in another system (%s)", RouteOnTheMap().c_str());

    // And everything back to what it was: a save by somebody who knows neither end of the route lets go of it.
    ClickRoutes("ui: tab 'Trade Routes'");
    ClickRoutes("ui: 'Look anywhere' button");
    Check(GameSaves(run, MadeUpSave(run, L"log-1.fl")) && LogCount(dropped) == drops + 2 && GameSaves(run, run.saveFrom) && LogLastNumber(listed) == 6,
          "flown: with that one let go of too, all six routes are listed again (%d)", LogLastNumber(listed));
}

// The game saves while another tab is up. The picked route is what the Map draws, so it has to
// follow without Trade Routes being looked at. Starts on Trade Routes with the run's later save
// read and all six routes listed; ends on the Map with nothing picked and an older save read.
void CheckPickFollowsTheSaves(const Run& run)
{
    // (Not the first one: gold for Delta Base is what the Map's own checks look for in the log.)
    const bool clicked = ClickRoutes("ui: route row 2");
    const std::string route = LogLastLine("ui: route picked: ");
    Check(clicked && route == "Gold, Planet Alpha to Gamma Outpost", "routes: another click picks another route (%s)", route.c_str());
    Check(ClickRoutes("ui: tab 'Map'"), "routes: the Map is brought up with it picked");

    const char* const dropped = "ui: route dropped";
    const char* const listed = "ui: trade routes: ";
    const int drops = LogCount(dropped), lists = LogCount(listed), shows = LogCount("ui: showing tab 'Trade Routes'");
    const bool again = GameSaves(run, run.saveFrom);
    const int listsNow = LogCount(listed);
    Check(again && listsNow == lists + 1 && LogCount(dropped) == drops,
          "routes: when the game saves with the Map up, the picked route is looked up again, once, and kept while it can still be flown (%d)", listsNow - lists);
    const bool older = GameSaves(run, MadeUpSave(run, L"two-systems.fl"));
    Check(older && LogCount(dropped) == drops + 1, "routes: a save that has never been to Gamma Outpost lets go of the route there");
    Check(LogCount("ui: showing tab 'Trade Routes'") == shows, "routes: all of that without Trade Routes having been brought up");
    // That pilot has been to two systems.
    int lit = 0, faint = 0;
    const std::string all = ReadLog();
    const size_t laid = all.rfind("ui: map: laid out "), counts = laid != std::string::npos ? all.find("ui: map: ", laid + 1) : laid;
    const bool counted = counts != std::string::npos && sscanf(all.c_str() + counts, "ui: map: %d systems lit, %d faint", &lit, &faint) == 2;
    Check(counted && lit == 2 && faint == 2, "routes: the Map has the systems that save does not know as faint dots, but for the one the game never shows (%d lit, %d faint)", lit, faint);
}

// A pilot who has spent everything. In the box 0 means that money is no object, which is not what
// an empty purse means. Starts on another tab with nothing picked; ends on Trade Routes with the
// run's later save read again and all six routes listed.
void CheckNoCredits(const Run& run)
{
    const char* const listed = "ui: trade routes: ";
    const char* const said = "ui: the pilot has no credits to buy cargo with";
    const int lists = LogCount(listed);
    const bool read = GameSaves(run, MadeUpSave(run, L"log-no-money.fl"));
    Check(read && LogLastLine("data: pilot: ").find("Trent, level 4, 0 credits, ") == 0, "routes: the test wrote the save of a pilot without a credit, and it was read");
    Check(LogCount(listed) == lists, "routes: with no route picked, a save that comes in under another tab costs no search");

    int says = LogCount(said);
    bool pressed = ClickRoutes("ui: tab 'Trade Routes'");
    std::string settings = LogLastLine(listed);
    Check(pressed && settings.find("0 routes (hold 35, credits 0, jumps 0, gates only 0, avoid locked 1, from -1, ") == 0 && LogCount(said) == says + 1,
          "routes: without a credit no route is listed, and the log says why (%s)", settings.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2k-no-credits.png");
    float x = 0, y = 0;
    const bool placed = LogLastPoint("ui: 'no credits' line centre at ", &x, &y);
    const int amber = placed ? PixelsOf(shot, x, y, 200.0f, 16.0f, kWarningAmber) : -1;
    Check(amber > 20, "routes: the line above the table says so too (%d pixels)", amber);

    // The box shows a 0 already. Typed in by hand it means something else all the same.
    TypeOver("ui: 'Credits' box", "0");
    settings = LogLastLine(listed);
    Check(settings.find("6 routes (hold 35, credits 0, ") == 0 && LogLastNumber("first row's profit ") == 8750,
          "routes: a 0 typed over the empty purse's own 0 means that money is no object (%s)", settings.c_str());
    PostKey(VK_RETURN);  // done with the box, so that the next click selects what is in it
    RenderFrames(3);

    // An amount that pays for little: a list that is short for want of money says so, and so does an empty one.
    const char* const little = "ui: routes out of reach with these credits: ";
    const struct { const char* typed; const char* list; const char* more; const wchar_t* file; } amounts[] = {
        {"40", "2 routes (hold 35, credits 40, ", "4", L"2k-few-credits.png"}, {"5", "0 routes (hold 35, credits 5, ", "6", L"2k-too-few-credits.png"}};
    for (const auto& amount : amounts) {
        TypeOver("ui: 'Credits' box", amount.typed);
        settings = LogLastLine(listed);
        PostKey(VK_RETURN);
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        RenderFrames(4);
        Capture(&shot);
        SavePng(shot, amount.file);
        const std::string all = ReadLog(), line = "ui: 'little money' line centre at ";
        const bool there = all.rfind(line) != std::string::npos && all.rfind(line) > all.rfind(listed) && LogLastPoint(line.c_str(), &x, &y);
        const int warned = there ? PixelsOf(shot, x, y, 200.0f, 16.0f, kWarningAmber) : -1;
        Check(settings.find(amount.list) == 0 && LogLastLine(little) == amount.more && warned > 20,
              "routes: with %s credits the line above the table says that money is what keeps the list short (%s; %s more; %d pixels)", amount.typed, settings.c_str(),
              LogLastLine(little).c_str(), warned);
    }


    TypeOver("ui: 'Credits' box", "500");
    settings = LogLastLine(listed);
    Check(settings.find("6 routes (hold 35, credits 500, ") == 0, "routes: an amount typed in is what the routes are then for (%s)", settings.c_str());
    // (5 of the 500 has been typed first, and 50, each with a list of its own.)
    const std::string after = ReadLog().substr(ReadLog().rfind(listed));
    Check(after.find(little) == std::string::npos, "routes: with money for every one of them nothing is said about money");
    PostKey(VK_RETURN);
    RenderFrames(3);
    TypeOver("ui: 'Credits' box", "0");
    settings = LogLastLine(listed);
    Check(settings.find("6 routes (hold 35, credits 0, ") == 0 && LogLastNumber("first row's profit ") == 8750,
          "routes: a 0 typed in still means that money is no object (%s; the first earns %d)", settings.c_str(), LogLastNumber("first row's profit "));
    says = LogCount(said);
    pressed = ClickRoutes("ui: 'My ship' button");
    settings = LogLastLine(listed);
    Check(pressed && settings.find("0 routes (hold 35, credits 0, ") == 0 && LogCount(said) == says + 1, "routes: 'My ship' puts the empty purse back (%s)", settings.c_str());

    says = LogCount(said);
    const bool paid = GameSaves(run, run.saveFrom);
    settings = LogLastLine(listed);
    Check(paid && settings.find("0 routes (hold 35, credits 12345, jumps 0, gates only 0, avoid locked 1, from 3, ") == 0 && LogCount(said) == says,
          "routes: with money again the fields follow the game (%s)", settings.c_str());
    pressed = ClickRoutes("ui: 'Look anywhere' button");
    settings = LogLastLine(listed);
    Check(pressed && settings.find("6 routes (hold 35, credits 12345, ") == 0, "routes: and the routes are back (%s)", settings.c_str());
}

// The rows the plugin has listed since then, as they stand from the top: what each has in its columns.
std::vector<std::vector<std::string>> RowsListed(size_t since)
{
    std::vector<std::vector<std::string>> rows;
    const std::string log = ReadLog(), marker = "ui: route listed ";
    for (size_t at = log.find(marker, since); at != std::string::npos; at = log.find(marker, at + 1)) {
        std::vector<std::string> cells(1);
        for (size_t i = at + marker.size(); i < log.size() && log[i] != '\r'; ++i) {
            if (log.compare(i, 3, " | ") == 0) {
                cells.emplace_back();
                i += 2;
            } else {
                cells.back() += log[i];
            }
        }
        if (cells[0] == "1")
            rows.clear();  // a newer list
        rows.push_back(std::move(cells));
    }
    return rows;
}

double Figure(std::string text)
{
    text.erase(std::remove(text.begin(), text.end(), ','), text.end());
    return atof(text.c_str());
}

// A press on a column's name puts the rows in the order of what is in it: each of the columns that are there,
// both ways. Ends as it began, by profit with the best first.
void CheckTheSorting()
{
    const struct { const char* header; size_t cell; bool name; } columns[] = {{"Commodity", 1, true}, {"Buy at", 2, true}, {"Price", 3, false}, {"Sell at", 4, true}, {"Price ", 5, false},
                                                                              {"Units", 6, false},   {"Jumps", 7, false}, {"Per jump", 9, false}, {"Profit", 8, false}};
    int pressed = 0;
    std::string wrong, left;
    for (const auto& column : columns) {
        const std::string header = "ui: routes: header '" + std::string(column.header) + "'";
        // (Of the headers only the newest list's count: a column can have gone since.)
        const std::string log = ReadLog();
        const size_t newest = log.rfind("ui: routes: header 'Commodity' centre at ");
        if (newest == std::string::npos || log.find(header + " centre at ", newest) == std::string::npos) {
            left += std::string(left.empty() ? "" : ", ") + column.header;
            continue;
        }
        bool up = false, down = false;
        for (int press = 0; press < 2; ++press) {
            const size_t before = LogEnd();
            const bool clicked = ClickRoutes(header.c_str());
            const std::vector<std::vector<std::string>> rows = RowsListed(before);
            const bool downwards = LogLastLine("ui: trade routes sorted by column ").find(" downwards; ") != std::string::npos;
            bool ordered = clicked && rows.size() >= 2 && LogHasSince(before, "ui: trade routes sorted by column ");
            const char* const few = clicked && rows.size() < 2 ? ", with fewer than two rows to go by" : "";
            for (size_t i = 1; ordered && i < rows.size(); ++i) {
                const std::string &above = rows[i - 1][column.cell], &below = rows[i][column.cell];
                const double step = column.name ? _stricmp(below.c_str(), above.c_str()) : Figure(below) - Figure(above);
                ordered = downwards ? step <= 0.0 : step >= 0.0;
            }
            (downwards ? down : up) = true;
            if (!ordered && wrong.empty())
                wrong = std::string("; not so by '") + column.header + (downwards ? "', downwards" : "', upwards") + few;
        }
        ++pressed;
        if ((!up || !down) && wrong.empty())
            wrong = std::string("; a second press on '") + column.header + "' does not turn it round";
    }
    Check(pressed >= 5 && wrong.empty(), "routes: a press on a column's name sorts by it, and a second one the other way (%d columns%s%s%s)", pressed, left.empty() ? "" : "; not there: ",
          left.c_str(), wrong.c_str());
    if (LogLastLine("ui: trade routes sorted by column ").find(" downwards; ") == std::string::npos)
        ClickRoutes("ui: routes: header 'Profit'");
}

// The same with a list of its own where the pilot's is too short: one row is in any order. With next to no
// money nothing starts where the pilot is, which brings the button to look anywhere; a 0 then means that
// money is no object. Afterwards the list is the one it was.
void CheckTheSortingOnMoreThanOne()
{
    const char* const listed = "ui: trade routes: ";
    const bool more = LogLastNumber(listed) < 2;
    if (more) {
        TypeOver("ui: 'Credits' box", "1");
        if (!RouteSettings("from -1"))
            ClickRoutes("ui: 'Look anywhere' button");
        TypeOver("ui: 'Credits' box", "0");
        Say("note  the pilot's own list has fewer than two routes; sorted instead: %s", LogLastLine(listed).c_str());
    }
    CheckTheSorting();
    if (more) {
        ClickRoutes("ui: 'My ship' button");
        if (LogLastNumber(listed) == 0)
            ClickRoutes("ui: 'Look anywhere' button");
    }
}

// Who patrols where is read last of all. Until it is there the Scan column must not say that somebody
// scans: whether the test sees it before that is a matter of how fast both are.
void CheckScanColumnWaits()
{
    const char* const counts = "ui: the Scan column of the routes counts those who patrol on the way";
    Check(WaitForLogSeconds("data: patrols: ", 20), "routes: who patrols where was read in the background");
    RenderFrames(6);
    Check(LogCount(counts) == 1, "routes: the Scan column counts those who fly patrols");
    const std::string log = ReadLog(), mark = "ui: first route's scan mark (";
    const std::string sooner = log.substr(0, log.find(counts));
    const size_t first = sooner.find(mark);
    if (first == std::string::npos)
        Say("note  the patrols were there before the first route was drawn");
    else
        Check(sooner.find(mark + "contraband") == std::string::npos && sooner.find(mark + "wanted") == std::string::npos,
              "routes: before that it named nobody (%s)", sooner.substr(first, sooner.find('\r', first) - first).c_str());
}

void CheckRoutesMore(const Run& run)
{
    Image shot;
    Check(ClickRoutes("ui: tab 'Trade Routes'"), "routes: a click brings the tab up again");
    CheckScanColumnWaits();
    const bool newerSave = run.miniData && !run.saveFrom.empty();
    if (newerSave)
        // The game has saved since: the pilot is in Delta (system 3) now. Nothing was typed over.
        Check(RouteSettings("(hold 35, credits 12345, jumps 0, gates only 0, avoid locked 1, from 3, skip hostile 0)"),
              "routes: the fields follow the newer save game (%s)", LogLastLine("ui: trade routes: ").c_str());

    // One-way again, from anywhere.
    const int nothing = LogCount("ui: nothing worth carrying starts in Delta");
    Check(ClickRoutes("ui: 'Round trip' box") && LogLastLine("ui: trade routes: ").find(" routes (hold") != std::string::npos,
          "routes: unticking Round trip lists one-way routes again");
    if (newerSave)
        Check(LogCount("ui: nothing worth carrying starts in Delta") == nothing + 1 && ClickRoutes("ui: 'Look anywhere' button") && RouteSettings("from -1"),
              "routes: 'Look anywhere' lets routes start in any system");
    if (run.miniData)
        // With show = all the pilot is still in Beta, where water starts: nothing asks to look anywhere.
        Check(LogLastNumber("ui: trade routes: ") == (run.everything ? 2 : 6), "routes: %d routes from there", LogLastNumber("ui: trade routes: "));

    // Typed over by hand, and put back.
    TypeOver("ui: 'Credits' box", "500");
    Check(RouteSettings("credits 500,"), "routes: credits can be typed over");
    if (newerSave) {
        // The game saves once more, with the pilot back in Beta: what was set by hand stays.
        Check(GameSaves(run, MadeUpSave(run, L"two-systems.fl")), "routes: the test wrote another save game, and it was read");
        Check(RouteSettings("credits 500,") && RouteSettings("from -1"), "routes: what was set by hand stays when the game saves (%s)",
              LogLastLine("ui: trade routes: ").c_str());
        Check(ClickRoutes("ui: 'My ship' button") && RouteSettings("(hold 35, credits 12345,") && RouteSettings("from 1,"),
              "routes: 'My ship' puts the hold, the credits and the start back (%s)", LogLastLine("ui: trade routes: ").c_str());
        Check(GameSaves(run, run.saveFrom) && RouteSettings("from 3,"),
              "routes: and from then on they follow the game again");
        ClickRoutes("ui: 'Look anywhere' button");
    } else {
        const bool put = ClickRoutes("ui: 'My ship' button");
        Check(put && !RouteSettings("credits 500,"), "routes: 'My ship' puts the credits back (%s)", LogLastLine("ui: trade routes: ").c_str());
        if (LogLastNumber("ui: trade routes: ") == 0)
            ClickRoutes("ui: 'Look anywhere' button");
    }
    if (LogLastNumber("ui: trade routes: ") == 0)
        ClickRoutes("ui: 'Skip hostile bases' box");

    if (newerSave) {
        // Gold from Planet Alpha to Delta Base leads, and Alpha's lawful factions scan for gold.
        Check(LogLastWord("ui: first route's scan mark (", ')') == "contraband", "routes: gold through Alpha carries the mark for contraband");
        float x = 0, y = 0;
        const bool placed = LogLastPoint("ui: first route's scan mark (contraband) centre at ", &x, &y);
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        RenderFrames(3);
        Capture(&shot);
        SavePng(shot, L"2f-routes-scanned.png");
        Check(placed && PixelIs(shot, x, y, kHostileRed), "routes: the mark is there, in red (0x%06lX at %.0f, %.0f)", PixelAt(shot, x, y), x, y);
    }

    CheckTheSortingOnMoreThanOne();

    const bool longList = LogLastNumber("ui: trade routes: ") > 40;
    const int picks = LogCount("ui: route picked: ");
    if (longList) {
        // A row at the bottom of a long list stands where the strip opens: the list moves up for it.
        // (Only a real install's data has that many. The strip is at least 80 pixels tall.)
        float x = 0, y = 0, buttonX = 0, buttonY = 0;
        LogLastPoint("ui: route row 1 centre at ", &x, &y);
        const float clickedAt = static_cast<float>(InsideTheWindow().bottom - 40);
        MovePointerTo(x, clickedAt);
        ClickPolled();
        RenderFrames(4);
        const bool placed = LogLastPoint("ui: picked row centre at ", &x, &y) && LogLastPoint("ui: route button 'map' centre at ", &buttonX, &buttonY);
        Check(placed && buttonY < clickedAt && y < buttonY - 20.0f, "routes: the strip that opens does not cover the picked row (clicked at %.0f, now at %.0f, buttons at %.0f)",
              clickedAt, y, buttonY);
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        RenderFrames(3);
        Capture(&shot);
        SavePng(shot, L"2j-last-row-picked.png");
    }

    // Picking a route. On the made-up data the third is gold from Planet Alpha to Beta Station
    // when routes may start anywhere, and the first is water when they start in Beta. On a long list
    // the click above has picked one, and the first rows have moved up out of sight for it.
    const char* const row = newerSave ? "ui: route row 3" : "ui: route row 1";
    const size_t before = LogEnd();
    const bool clicked = longList || ClickRoutes(row);
    Check(clicked && LogCount("ui: route picked: ") == picks + 1, "routes: a click picks a route (%s)", LogLastLine("ui: route picked: ").c_str());
    if (newerSave) {
        Check(LogLastLine("ui: route picked: ") == "Gold, Planet Alpha to Beta Station", "routes: the one that was clicked");
        Check(LogHasSince(before, "ui: route says: Buy 35 x Gold at Planet Alpha (Alpha) for 50 each, 1,750 in all.") &&
              LogHasSince(before, "ui: route says: Sell at Beta Station (Beta) for 150 each, 5,250 in all.") &&
              LogHasSince(before, "ui: route says: Profit 3,500 over 1 jump: Alpha > Beta."), "routes: the strip spells out what to buy, where to sell it, the profit and the way");
        Check(LogHasSince(before, "ui: route says: Owned by Alpha Navy, hostile to you (-0.70).") &&
              LogHasSince(before, "ui: route says: Owned by Alpha Police, friendly to you (0.65)."), "routes: it says who owns each end and how they regard the pilot");
        Check(LogHasSince(before, "ui: route says: Contraband: Alpha Police and Alpha Navy scan for it in Alpha."), "routes: it names who makes the cargo contraband, and where");
        // Of those who want it only the Anglers patrol on this way. The Bandits fly in both systems
        // but patrol neither, and only patrols look into holds; the faction without a name or a
        // legality, which wants gold too, is not mentioned either.
        Check(LogHasSince(before, "ui: route says: Robbers want it for themselves: Anglers in Beta.") && !LogHasSince(before, "Bandits"),
              "routes: and which pirates' patrols want it, and where; those who fly there and patrol nothing are not named");
    }
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Capture(&shot);
    SavePng(shot, L"2g-route-picked.png");

    PressAndReturn("map", "Map");
    PressAndReturn("commodity", "Items", "ui: item tab: asked to show '", "\n", ", ");
    PressAndReturn("buy base", "Stations", "ui: station tab: asked to show base '", ", ", " to ");
    PressAndReturn("sell base", "Stations", "ui: station tab: asked to show base '", " to ", "\n");

    float x = 0, y = 0, first = 0, second = 0;
    const std::string says = "ui: route tooltip says: ";
    // (By the list that is up: a longer one before it has left the place of a second row in the log.)
    const bool more = LogLastNumber("ui: trade routes: ") > 1 && LogLastPoint("ui: route row 1 centre at ", &x, &first) &&
                      LogLastPoint("ui: route row 2 centre at ", &x, &second) && second > first;
    const bool placed = Check(LogLastPoint("ui: picked row centre at ", &x, &y), "routes: the picked row can be pointed at");
    // Pointing at another row brings its details up, with all that the table can have left out for want of room.
    if (placed && more) {
        const size_t pointed = LogEnd();
        MovePointerTo(x, longList ? y - (second - first) : second);  // beside the picked one: on the way to that there is no other
        RenderFor(500);
        const std::vector<std::vector<std::string>> rows = RowsListed(pointed);
        // The last of them: on its way the pointer crosses others.
        const auto asked = std::find_if(rows.rbegin(), rows.rend(), [](const std::vector<std::string>& one) { return one[0] == "pointed at" && one.size() == 10; });
        const std::vector<std::string> cell = Check(asked != rows.rend(), "routes: another row can be pointed at") ? *asked : std::vector<std::string>(10, "?");
        Check(LogHasSince(pointed, (says + "Buy " + cell[6] + " x " + cell[1] + " at " + cell[2] + " (").c_str()) && LogHasSince(pointed, (") for " + cell[3] + " each, ").c_str()) &&
                  LogHasSince(pointed, (says + "Sell at " + cell[4] + " (").c_str()) && LogHasSince(pointed, (") for " + cell[5] + " each, ").c_str()) &&
                  LogHasSince(pointed, (says + "Profit " + cell[8] + " ").c_str()),
              "routes: pointing at it tells the units, both prices and the profit (%s of %s, %s to %s, for %s and %s: %s)", cell[6].c_str(), cell[1].c_str(), cell[2].c_str(), cell[4].c_str(),
              cell[3].c_str(), cell[5].c_str(), cell[8].c_str());
        Capture(&shot);
        SavePng(shot, L"2h-route-tooltip.png");
        // The strip tells all of the picked row: a tooltip on that would only lie over the strip's buttons.
        const size_t onPicked = LogEnd();
        MovePointerTo(x, y);
        RenderFor(500);
        // On its way the pointer may cross other rows, which have theirs.
        const std::string picked = LogLastLine("ui: route listed as picked | ");
        Check(!picked.empty() && !LogHasSince(onPicked, ("ui: route listed pointed at | " + picked).c_str()), "routes: the picked row brings no tooltip, as the strip says it all (%s)",
              picked.c_str());
    }

    if (newerSave) {
        // The same two bases are among the round trips, so the pick is kept; clicked again, it tells both ways.
        const int dropped = LogCount("ui: route dropped");
        Check(ClickRoutes("ui: 'Round trip' box") && LogLastNumber("ui: trade routes: ") == 4 && LogCount("ui: route dropped") == dropped,
              "routes: a picked route that is still listed stays picked");
        const size_t oneWay = LogEnd();
        Check(ClickRoutes("ui: route row 3") && LogHasSince(oneWay, "ui: route says: Out: Buy 35 x Gold at Planet Alpha (Alpha) for 50 each, 1,750 in all.") &&
              LogHasSince(oneWay, "ui: route says: Back: Buy 35 x Water at Beta Station (Beta) for 10 each, 350 in all.") &&
              LogHasSince(oneWay, "ui: route says: Together: profit 4,550 over 2 jumps (2,275 a jump)."), "routes: a picked round trip is spelled out both ways");
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
        RenderFrames(3);
        Capture(&shot);
        SavePng(shot, L"2i-round-trip-picked.png");
        ClickRoutes("ui: 'Round trip' box");

        CheckPickWhileItIsFlown(run);
        CheckPickFollowsTheSaves(run);
        CheckNoCredits(run);
        Check(ClickRoutes("ui: route row 3") && LogLastLine("ui: route picked: ") == "Gold, Planet Alpha to Beta Station", "routes: the gold for Beta Station is picked again");
    }

    // The list without the hostile bases no longer has that route. That says nothing against flying
    // the one that was picked: it stays until another is.
    if (newerSave) {
        const int dropped = LogCount("ui: route dropped");
        Check(ClickRoutes("ui: 'Skip hostile bases' box") && LogLastNumber("ui: trade routes: ") == 1 && LogCount("ui: route dropped") == dropped,
              "routes: a picked route that a setting takes off the list stays picked");
        Check(LogLastWord("ui: first route's scan mark (", ')') == "none", "routes: nobody scans for the water that is left");
        // The Map's checks begin with nothing picked. That water goes to Delta Base, where the
        // pilot of an older save has never been.
        Check(ClickRoutes("ui: route row 1") && LogLastLine("ui: route picked: ") == "Water, Beta Station to Delta Base" && GameSaves(run, MadeUpSave(run, L"two-systems.fl")) &&
                  LogCount("ui: route dropped") == dropped + 1 && GameSaves(run, run.saveFrom) && LogLastNumber("ui: trade routes: ") == 1,
              "routes: the one picked instead is let go of by a save that does not know where it goes");
    }
}
