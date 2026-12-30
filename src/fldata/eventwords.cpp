#include "eventwords.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

#include "flhash.h"
#include "format.h"

namespace fl {
namespace {

using Leads = Piece::Leads;
using Tone = Piece::Tone;
using Group = std::vector<const Event*>;  // what one line tells: never empty

// How many changes in standing are named that cross no line, and how big they have to be for it.
constexpr size_t kNamedChanges = 3;
constexpr double kNamedChange = 0.1;

// --- pieces ---------------------------------------------------------------------------------------

void Say(Words* words, std::string text, Tone tone = Tone::Plain)
{
    Piece piece;
    piece.text = std::move(text);
    piece.tone = tone;
    words->push_back(std::move(piece));
}

void Name(Words* words, const std::string& text, Leads leads, int index)
{
    Piece piece;
    piece.text = text;
    piece.leads = index >= 0 ? leads : Leads::Nowhere;
    piece.index = index >= 0 ? index : -1;
    words->push_back(std::move(piece));
}

void Append(Words* words, const Words& more) { words->insert(words->end(), more.begin(), more.end()); }

// "a, b and c". Where the entries have an "and" of their own, `last` is ", and ".
void List(Words* words, const std::vector<Words>& entries, const char* last = " and ")
{
    for (size_t i = 0; i < entries.size(); ++i) {
        if (i > 0)
            Say(words, i + 1 == entries.size() ? last : ", ");
        Append(words, entries[i]);
    }
}

void NameBase(Words* words, const Place& place)
{
    if (place.base >= 0 || !place.baseName.empty())
        Name(words, place.baseName, Leads::Base, place.base);
    else
        Say(words, "an unknown base");
}

void NameSystem(Words* words, const std::string& name, int system)
{
    if (name.empty())
        Say(words, "an unknown system");
    else
        Name(words, name, Leads::System, system);
}

// --- figures ----------------------------------------------------------------------------------------

std::string Count(int count) { return FormatNumber(count); }

std::string Two(double value)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%.2f", value);
    return std::string(text) == "-0.00" ? "0.00" : text;
}

// Of a part that is not whole, so never 100.
std::string Percent(double condition)
{
    return std::to_string(std::clamp(static_cast<int>(std::floor(condition * 100.0 + 1e-6)), 0, 99)) + "%";
}

std::string Amount(double credits, Money money)
{
    if (std::llround(credits) == 0)
        return {};
    return std::string(money == Money::AddsUp ? "exactly " : money == Money::Estimated ? "about " : "") + ChangeText(credits);
}

std::string Capital(std::string text)
{
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z')
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    return text;
}

// A page of the diary on one line, without the heading the game puts over it ("*PERSONAL ENTRY:").
std::string PageText(const std::string& text)
{
    size_t from = 0;
    if (!text.empty() && text[0] == '*') {
        const size_t end = text.find_first_of("\r\n");
        if (end != std::string::npos && end > 0 && text[end - 1] == ':')
            from = end;
    }
    std::string line;
    for (size_t i = from; i < text.size(); ++i) {
        const bool space = static_cast<unsigned char>(text[i]) <= ' ';
        if (!space)
            line += text[i];
        else if (!line.empty() && line.back() != ' ')
            line += ' ';
    }
    while (!line.empty() && line.back() == ' ')
        line.pop_back();
    return line;
}

Topic TopicOf(EventKind kind)
{
    switch (kind) {
    case EventKind::Sold:
    case EventKind::Bought:
    case EventKind::PickedUp:
    case EventKind::Lost:
    case EventKind::OtherMoney:
        return Topic::Trade;
    case EventKind::MissionTaken:
    case EventKind::MissionDone:
    case EventKind::MissionFailed:
    case EventKind::MissionGivenUp:
    case EventKind::StoryReached:
    case EventKind::StoryNote:
        return Topic::Missions;
    case EventKind::Destroyed:
    case EventKind::Damaged:
    case EventKind::Used:
        return Topic::Combat;
    case EventKind::LevelChanged:
    case EventKind::StandingChanged:
        return Topic::Standing;
    case EventKind::Repaired:
    case EventKind::ShipChanged:
    case EventKind::Removed:
    case EventKind::Fitted:
        return Topic::Ship;
    default:
        return Topic::Travel;
    }
}

// --- one flight ---------------------------------------------------------------------------------------

class Telling {
public:
    Telling(const Narrator& narrator, const Flight& flight) : narrator_(narrator), flight_(flight)
    {
        for (const Event& event : flight.events) {
            guessed_ = guessed_ || event.money == Money::Estimated;
            left_ = event.kind == EventKind::Left ? &event : left_;
            landed_ = event.kind == EventKind::Landed ? &event : landed_;
        }
    }

    std::vector<Chapter> Chapters()
    {
        std::vector<Chapter> chapters;
        for (const When when : {When::AtStart, When::Flight, When::AtEnd, When::Overall}) {
            Chapter chapter;
            chapter.when = when;
            Titles(&chapter);
            for (const Group& group : Groups(when))
                Lines(group, &chapter.lines);
            if (when == When::Overall && !flight_.cargo.empty())
                chapter.lines.push_back(Hold());
            if (chapter.titleIsEvent || !chapter.lines.empty())
                chapters.push_back(std::move(chapter));
        }
        return chapters;
    }

private:
    void Titles(Chapter* chapter) const
    {
        const auto at = [](const Place& place) {
            Words words;
            if (place.base >= 0 || !place.baseName.empty()) {
                Say(&words, "At ");
                NameBase(&words, place);
            } else {
                Say(&words, Capital(PlaceText(place)));
            }
            return words;
        };
        const Event* event = nullptr;
        switch (chapter->when) {
        case When::AtStart:
            chapter->place = at(flight_.from);
            break;
        case When::Flight:
            Say(&chapter->place, "In flight");
            event = left_;
            break;
        case When::AtEnd:
            chapter->place = at(flight_.to);
            event = landed_;
            break;
        default:
            Say(&chapter->place, "All in all");
        }
        chapter->titleIsEvent = event != nullptr;
        if (event != nullptr) {
            Say(&chapter->title, event == left_ ? "Took off from " : "Landed on ");
            NameBase(&chapter->title, event->place);
        } else {
            chapter->title = chapter->place;
        }
    }

    // Whether two events of the same time and kind are told in one line.
    static bool Together(const Event& a, const Event& b)
    {
        if (a.kind != b.kind)
            return false;
        switch (a.kind) {
        case EventKind::Fitted:
        case EventKind::Removed:
            if ((a.traded > 0) != (b.traded > 0))
                return false;
            [[fallthrough]];
        case EventKind::Sold:
        case EventKind::Bought:
            return a.place.base == b.place.base && a.PlaceIsKnown() == b.PlaceIsKnown();
        case EventKind::FoundSystem:
        case EventKind::FoundBase:
        case EventKind::UsedHole:
        case EventKind::FoundHole:
        case EventKind::Destroyed:
        case EventKind::PickedUp:
        case EventKind::Used:
        case EventKind::Lost:
        case EventKind::StoryReached:
        case EventKind::StoryNote:
        case EventKind::StandingChanged:
            return true;
        default:
            return false;
        }
    }

    std::vector<Group> Groups(When when) const
    {
        std::vector<Group> groups;
        for (const Event& event : flight_.events) {
            if (event.when != when || &event == left_ || &event == landed_)
                continue;
            const auto known = std::find_if(groups.begin(), groups.end(), [&](const Group& group) { return Together(*group.front(), event); });
            if (known != groups.end())
                known->push_back(&event);
            else
                groups.push_back({&event});
        }
        // All in all: the level and the credits before the long list of who thinks what.
        if (when == When::Overall)
            std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) {
                const auto last = [](const Group& group) { return group.front()->kind == EventKind::StandingChanged; };
                return !last(a) && last(b);
            });
        return groups;
    }

    // The base a chapter is about; -1 for one that is about none.
    int Here(When when) const { return when == When::AtStart ? flight_.from.base : when == When::AtEnd ? flight_.to.base : -1; }

    // ", probably at Gamma Outpost"; for the base the chapter is about ", probably here", or nothing if it is known.
    void At(Words* words, const Event& event) const
    {
        const bool here = event.place.base == Here(event.when), known = event.PlaceIsKnown();
        if (event.place.base < 0 || (here && known))
            return;
        Say(words, known ? " at " : here ? ", probably here" : ", probably at ");
        if (!here)
            NameBase(words, event.place);
    }

    Words Good(const Event& event, bool alwaysCounted) const
    {
        Words words;
        if (event.count != 1 || alwaysCounted || event.what.name.empty())
            Say(&words, Count(event.count) + " ");
        const std::string name = narrator_.GoodName(event.what, event.ware);
        if (name.empty())
            Say(&words, "of something unknown");
        else
            Name(&words, name, Leads::Good, event.what.index);
        if (event.forMission)
            Say(&words, " (for a mission)", Tone::Quiet);
        if (event.traded > 0 && event.traded < event.count)
            Say(&words, " (" + Count(event.traded) + " of them " + (event.kind == EventKind::Removed ? "sold" : "bought") + ")", Tone::Quiet);
        return words;
    }

    // What the events of a line did to the credits, and what each of them had in it.
    static void Credits(const Group& group, const std::vector<Words>& entries, EventLine* line)
    {
        Money money = Money::None;
        int shares = 0;
        for (const Event* event : group) {
            line->credits += event->credits;
            if (event->money != Money::None)
                money = money == Money::None ? event->money : std::min(money, event->money);  // the least known of them
            shares += event->credits != 0.0 ? 1 : 0;
        }
        line->amount = Amount(line->credits, money);
        if (shares < 2)
            return;
        for (size_t i = 0; i < group.size() && i < entries.size(); ++i)
            if (group[i]->credits != 0.0)
                line->shares.push_back(TextOf(entries[i]) + ": " + Amount(group[i]->credits, group[i]->money));
    }

    // "Sold " 30 Gold, 20 Water and 2 H-Fuel
    void Goods(const Group& group, const char* verb, bool alwaysCounted, EventLine* line) const
    {
        std::vector<Words> entries;
        for (const Event* event : group)
            entries.push_back(Good(*event, alwaysCounted));
        Say(&line->words, verb);
        List(&line->words, entries);
        Credits(group, entries, line);
    }

    // "Finished 2 missions for Liberty Navy against Liberty Rogues"
    void Mission(const Event& event, const char* verb, EventLine* line) const
    {
        const bool named = !event.what.name.empty();
        // More of them than the ones whose faction is known.
        const bool more = !named && !event.story && std::any_of(flight_.events.begin(), flight_.events.end(), [&event](const Event& other) {
            return other.kind == event.kind && !other.story && !other.what.name.empty();
        });
        const std::string which = more ? "more missions" : "missions";
        Say(&line->words, std::string(verb) + (event.count > 1 ? Count(event.count) + " " + which : more ? "another mission" : "a mission"));
        if (event.story)
            Say(&line->words, " of the story");
        else if (!named)
            Say(&line->words, " from the job board");
        if (named) {
            Say(&line->words, " for ");
            Name(&line->words, event.what.name, Leads::Faction, event.what.index);
        }
        if (!event.against.name.empty()) {
            Say(&line->words, " against ");
            Name(&line->words, event.against.name, Leads::Faction, event.against.index);
        }
        line->credits = event.credits;
        line->amount = Amount(event.credits, event.money);
    }

    // "probably by way of the gate to Texas, the jump holes to New York and Colorado, and the gate to Galileo"
    void Way(const Event& event, EventLine* line) const
    {
        Words* const words = &line->words;
        Say(words, "Made " + Count(event.count) + (event.count == 1 ? " jump" : " jumps"));
        if (event.way.empty())
            return;
        Say(words, event.supported ? ", probably by way of " : ", perhaps by way of ");
        const auto back = [](const Hop& hop) { return hop.from >= 0 ? hop.from == hop.to : hop.fromName == hop.toName; };
        std::vector<Words> parts;
        for (size_t i = 0; i < event.way.size();) {
            size_t end = i + 1;  // those of one kind in a row
            while (end < event.way.size() && event.way[end].kind == event.way[i].kind && back(event.way[end]) == back(event.way[i]) && !back(event.way[i]))
                ++end;
            const JumpKind kind = event.way[i].kind;
            Words part;
            Say(&part, std::string("the ") + (kind == JumpKind::Gate ? "gate" : kind == JumpKind::Hole ? "jump hole" : "passage") + (end - i > 1 ? "s" : "") +
                           (back(event.way[i]) ? " back into " : " to "));
            std::vector<Words> names;
            for (; i < end; ++i) {
                names.emplace_back();
                NameSystem(&names.back(), event.way[i].toName, event.way[i].to);
            }
            List(&part, names);
            parts.push_back(std::move(part));
        }
        List(words, parts, ", and ");
        if (!event.supported)
            Say(words, "; the map in the save does not have all of it", Tone::Quiet);
    }

    // "First landing on Trenton Outpost and Newark Station in New York, and on Planet Denver in Colorado"
    void Landings(const Group& group, Words* words) const
    {
        std::vector<Group> systems;
        for (const Event* event : group) {
            const auto known = std::find_if(systems.begin(), systems.end(), [event](const Group& of) { return of.front()->place.system == event->place.system; });
            if (known != systems.end())
                known->push_back(event);
            else
                systems.push_back({event});
        }
        std::vector<Words> parts;
        for (const Group& system : systems) {
            std::vector<Words> bases;
            for (const Event* event : system) {
                bases.emplace_back();
                NameBase(&bases.back(), event->place);
            }
            parts.emplace_back();
            Say(&parts.back(), "on ");
            List(&parts.back(), bases);
            Say(&parts.back(), " in ");
            NameSystem(&parts.back(), system.front()->place.systemName, system.front()->place.system);
        }
        Say(words, "First landing ");
        List(words, parts, ", and ");
    }

    void Holes(const Group& group, const char* one, const char* many, Words* words) const
    {
        std::vector<Words> parts;
        for (const Event* event : group) {
            if (event->way.empty())
                continue;
            const Hop& hop = event->way.front();
            parts.emplace_back();
            NameSystem(&parts.back(), hop.fromName, hop.from);
            Say(&parts.back(), hop.fromName == hop.toName ? " back to " : " to ");
            NameSystem(&parts.back(), hop.toName, hop.to);
        }
        Say(words, group.size() == 1 ? one : many + Count(static_cast<int>(group.size())) + " jump holes");
        Say(words, parts.empty() ? "" : ": ");
        List(words, parts, ", and ");
    }

    void Standings(const Group& group, std::vector<EventLine>* lines) const
    {
        const auto entry = [](const Event& event, bool crossed) {
            Words words;
            if (event.what.name.empty())
                Say(&words, kUnknownFaction);
            else
                Name(&words, event.what.name, Leads::Faction, event.what.index);
            const std::string before = Two(event.before), after = Two(event.after);
            Say(&words, crossed && before == after ? " (only just, at " + after + ")" : " (" + before + " to " + after + ")", Tone::Quiet);
            return words;
        };
        const auto line = [&](const char* label, Tone tone, const std::vector<Words>& entries) {
            if (entries.empty())
                return;
            EventLine made;
            made.topic = Topic::Standing;
            Say(&made.words, label, tone);
            Say(&made.words, ": ");
            List(&made.words, entries);
            lines->push_back(std::move(made));
        };
        const struct {
            Crossing crossing;
            const char* label;
            Tone tone;
        } crossings[] = {{Crossing::BecameHostile, "Now hostile", Tone::Loss},
                         {Crossing::BecameFriendly, "Now friendly", Tone::Gain},
                         {Crossing::NoLongerHostile, "No longer hostile", Tone::Plain},
                         {Crossing::NoLongerFriendly, "No longer friendly", Tone::Plain}};
        const size_t before = lines->size();
        for (const auto& kind : crossings) {
            std::vector<Words> entries;
            for (const Event* event : group)
                if (event->crossing == kind.crossing)
                    entries.push_back(entry(*event, true));
            line(kind.label, kind.tone, entries);
        }
        // They come the biggest first.
        std::vector<Words> biggest, small;
        for (const Event* event : group) {
            if (event->crossing != Crossing::None)
                continue;
            const bool big = biggest.size() < kNamedChanges && small.empty() && std::fabs(event->after - event->before) >= kNamedChange - 1e-7;
            (big ? biggest : small).push_back(entry(*event, false));
        }
        line("Changed most", Tone::Plain, biggest);
        if (small.empty())
            return;
        EventLine rest;
        rest.topic = Topic::Standing;
        Say(&rest.words, Count(static_cast<int>(small.size())) + (lines->size() > before ? " smaller change" : " small change") + (small.size() == 1 ? "" : "s") +
                             " in standing");
        rest.folded = std::move(small);
        lines->push_back(std::move(rest));
    }

    void Story(const Group& group, Words* words) const
    {
        std::string titles, mission;
        for (const Event* event : group) {
            const std::string title = PageText(event->text);
            if (title.empty())
                continue;
            // "Mission 05: Route to Sprague": the mission is named once.
            const size_t colon = title.find(": ");
            const std::string name = colon != std::string::npos ? title.substr(0, colon) : std::string();
            titles += (titles.empty() ? "" : "; ") + (!name.empty() && name == mission ? title.substr(colon + 2) : title);
            mission = name;
        }
        Say(words, titles.empty() ? "The story went on" : "The story: " + titles);
    }

    EventLine Hold() const
    {
        EventLine line;
        line.topic = Topic::Trade;
        std::vector<Words> entries;
        for (const Flight::Load& load : flight_.cargo) {
            Event event;
            event.what = load.good;
            event.count = load.count;
            event.ware = Ware::Commodity;
            entries.push_back(Good(event, true));
        }
        Say(&line.words, "In the hold at the end: ");
        List(&line.words, entries);
        return line;
    }

    void Lines(const Group& group, std::vector<EventLine>* lines) const
    {
        const Event& event = *group.front();
        if (event.kind == EventKind::StandingChanged) {
            Standings(group, lines);
            return;
        }
        EventLine line;
        line.topic = TopicOf(event.kind);
        Words* const words = &line.words;
        switch (event.kind) {
        case EventKind::Began:
            Say(words, "The log begins here, with " + FormatNumber(event.credits) + " credits");
            break;
        case EventKind::Repaired:
            Say(words, "The ship was repaired: " +
                           (event.count > 1 ? "the worst of " + Count(event.count) + " parts had been" : std::string(event.count == 1 ? "one part had been" : "it had been")) +
                           " down to " + Percent(event.before));
            Say(words, ". What it cost is not in the saves", Tone::Quiet);
            break;
        case EventKind::Sold:
            Goods(group, "Sold ", true, &line);
            At(words, event);
            break;
        case EventKind::Bought:
            Goods(group, "Bought ", true, &line);
            At(words, event);
            break;
        case EventKind::ShipChanged:
            Say(words, event.what.name.empty() ? "New ship, of a type this install does not know" : "New ship: " + event.what.name);
            if (!event.old.name.empty())
                Say(words, ", in place of the " + event.old.name);
            At(words, event);
            line.credits = event.credits;
            line.amount = Amount(event.credits, event.money);
            break;
        case EventKind::Removed:
            Goods(group, event.traded > 0 ? "Removed and sold " : "Removed ", false, &line);
            At(words, event);
            break;
        case EventKind::Fitted:
            Goods(group, event.traded > 0 ? "Bought and fitted " : "Fitted ", false, &line);
            At(words, event);
            break;
        case EventKind::MissionTaken:
            Mission(event, "Took ", &line);
            At(words, event);
            if (event.amount > 0.0)
                Say(words, ", which pays " + FormatNumber(event.amount));
            break;
        case EventKind::Left:  // more than one of them: the first is the chapter's title
            Say(words, "Took off from ");
            NameBase(words, event.place);
            break;
        case EventKind::Landed:
            Say(words, "Landed on ");
            NameBase(words, event.place);
            break;
        case EventKind::Travelled:
            Way(event, &line);
            break;
        case EventKind::FoundSystem: {
            std::vector<Words> systems;
            for (const Event* one : group) {
                systems.emplace_back();
                NameSystem(&systems.back(), one->place.systemName, one->place.system);
            }
            Say(words, "First time in ");
            List(words, systems);
            break;
        }
        case EventKind::FoundBase:
            Landings(group, words);
            break;
        case EventKind::UsedHole:
            Holes(group, "First flight through a jump hole", "First flight through ", words);
            break;
        case EventKind::FoundHole:
            Holes(group, "Found a jump hole", "Found ", words);
            break;
        case EventKind::Charted:
            Say(words, Count(event.count) + (event.count == 1 ? " more thing came onto the map" : " more things came onto the map"));
            break;
        case EventKind::Destroyed: {
            std::vector<Words> ships;
            int all = 0;
            for (const Event* one : group) {
                all += one->count;
                ships.emplace_back();
                Say(&ships.back(), Count(one->count) + " " + (one->what.name.empty() ? "of an unknown type" : one->what.name));
            }
            Say(words, group.size() > 1 ? "Destroyed " + Count(all) + " ships: " : "Destroyed ");
            List(words, ships);
            break;
        }
        case EventKind::Damaged:
            Say(words, "The ship was damaged: " + (event.count > 1    ? Count(event.count) + " parts, the worst down to "
                                                   : event.count == 1 ? std::string("one part, down to ")
                                                                      : std::string("down to ")) +
                           Percent(event.after));
            break;
        case EventKind::PickedUp:
            Goods(group, "Picked up ", true, &line);
            break;
        case EventKind::Used:
            Goods(group, "Used ", true, &line);
            break;
        case EventKind::Lost:
            Goods(group, "Lost or handed over: ", true, &line);
            break;
        case EventKind::MissionDone:
            Mission(event, "Finished ", &line);
            if (line.amount.empty())
                Say(words, ", pay not in the saves", Tone::Quiet);
            break;
        case EventKind::MissionFailed:
            Mission(event, "Failed ", &line);
            break;
        case EventKind::MissionGivenUp:
            Mission(event, "Gave up ", &line);
            break;
        case EventKind::StoryReached:
            Story(group, words);
            break;
        case EventKind::StoryNote:
            Say(words, group.size() == 1 ? "A new page in the diary" : Count(static_cast<int>(group.size())) + " new pages in the diary");
            for (const Event* one : group) {
                const std::string page = PageText(one->text);
                if (page.empty())
                    continue;
                line.folded.emplace_back();
                Say(&line.folded.back(), page);
            }
            break;
        case EventKind::LevelChanged:
            Say(words, event.number > event.numberBefore ? "Reached level " + Count(event.number) + ", up from " + Count(event.numberBefore)
                                                         : "Level " + Count(event.number) + ", down from " + Count(event.numberBefore));
            break;
        case EventKind::OtherMoney:
            line.credits = event.credits;
            // What is left over from a guess is one as well.
            line.amount = Amount(event.credits, guessed_ ? Money::Estimated : Money::None);
            Say(words, event.credits < 0.0 ? "Costs the saves cannot break down" : "Income the saves cannot break down");
            Say(words, event.credits < 0.0 ? ": usually repairs, and supplies bought and used up on the way" : ": usually loot sold along the way, and mission pay the saves do not name",
                Tone::Quiet);
            break;
        default:
            return;
        }
        lines->push_back(std::move(line));
    }

    const Narrator& narrator_;
    const Flight& flight_;
    bool guessed_ = false;  // some of the flight's credits are listed prices
    const Event* left_ = nullptr;
    const Event* landed_ = nullptr;
};

}  // namespace

const char* TopicName(Topic topic)
{
    switch (topic) {
    case Topic::Travel: return "Travel";
    case Topic::Trade: return "Trade";
    case Topic::Missions: return "Missions";
    case Topic::Combat: return "Combat";
    case Topic::Standing: return "Standing";
    case Topic::Ship: return "Ship";
    }
    return "";
}

const char* TopicNote(Topic topic)
{
    switch (topic) {
    case Topic::Travel: return "Taking off and landing, jumps, places found.";
    case Topic::Trade: return "Goods bought, sold, picked up and lost, and the credits that are left over.";
    case Topic::Missions: return "Missions of the job board and of the story, and the diary.";
    case Topic::Combat: return "Ships destroyed, damage taken, ammunition and kits used up.";
    case Topic::Standing: return "Your level, and how the factions regard you.";
    case Topic::Ship: return "New ships, equipment fitted and taken off, repairs.";
    }
    return "";
}

std::string TextOf(const Words& words)
{
    std::string text;
    for (const Piece& piece : words)
        text += piece.text;
    return text;
}

std::string TextOf(const EventLine& line) { return TextOf(line.words) + (line.amount.empty() ? "" : " [" + line.amount + "]"); }

std::vector<Chapter> Only(const std::vector<Chapter>& chapters, const bool (&shown)[kTopics])
{
    const bool travel = shown[static_cast<int>(Topic::Travel)];
    std::vector<Chapter> kept;
    for (const Chapter& chapter : chapters) {
        Chapter part;
        part.when = chapter.when;
        part.title = travel ? chapter.title : chapter.place;
        part.place = chapter.place;
        part.titleIsEvent = travel && chapter.titleIsEvent;
        for (const EventLine& line : chapter.lines)
            if (shown[static_cast<int>(line.topic)])
                part.lines.push_back(line);
        if (part.titleIsEvent || !part.lines.empty())
            kept.push_back(std::move(part));
    }
    return kept;
}

std::string PlayedText(double seconds)
{
    const double minutes = std::floor((seconds > 0.0 && seconds < 1e12 ? seconds : 0.0) / 60.0);
    const long long hours = static_cast<long long>(minutes / 60.0);
    const int rest = static_cast<int>(minutes - static_cast<double>(hours) * 60.0);
    char text[48];
    if (hours > 0)
        std::snprintf(text, sizeof(text), "%lld h %02d min", hours, rest);
    else
        std::snprintf(text, sizeof(text), "%d min", rest);
    return text;
}

std::string ChangeText(double credits)
{
    if (std::fabs(credits) < 1.0e18 && std::llround(credits) == 0)
        return "0";  // not "-0"
    return (credits > 0.0 ? "+" : "") + FormatNumber(credits);
}

std::string PlaceText(const Place& place)
{
    if (!place.baseName.empty())
        return place.baseName;
    if (!place.systemName.empty())
        return "in space, " + place.systemName;
    return "an unknown place";
}

Narrator::Narrator(const Catalog& catalog) : catalog_(catalog)
{
    const Index& index = catalog.index;
    std::unordered_map<std::string, Ware> known;
    for (size_t i = 0; i < index.goods.goods.size() && i < index.goodNames.size(); ++i) {
        const Ware ware = catalog.WareOf(CreateId(index.goods.goods[i].nickname));
        const auto [seen, isNew] = known.emplace(index.goodNames[i], ware);
        if (!isNew && seen->second != ware)
            shared_.insert(index.goodNames[i]);
    }
}

std::string Narrator::GoodName(const Thing& good, Ware ware) const
{
    if (ware == Ware::None || shared_.count(good.name) == 0)
        return good.name;
    return good.name + (ware == Ware::Supplies ? " (ammunition)" : ware == Ware::Equipment ? " (launcher)" : " (goods)");
}

FlightWords Narrator::Tell(const Flight& flight) const
{
    FlightWords words;
    const std::string from = Capital(PlaceText(flight.from)), to = PlaceText(flight.to);
    if (flight.state == Flight::State::OnBase)
        words.route = from + ", still there";
    else if (flight.from.base >= 0 && flight.from.base == flight.to.base)
        words.route = from + " and back";
    else
        words.route = from + " > " + to;
    words.time = PlayedText(flight.seconds);
    const bool known = flight.boughtToGoOn == 0.0 || flight.onwardIsKnown;
    const char* const about = known ? "" : "about ";
    words.credits = about + ChangeText(flight.credits - flight.boughtToGoOn);
    if (flight.boughtToGoOn != 0.0) {
        words.onward = about + ChangeText(flight.boughtToGoOn);
        words.onwardNote = std::string("Not in it: what was ") + (known ? "" : "probably ") + "bought at " + to + " for the way on, " +
                           (flight.onwardTradedIn ? "less what was traded in there, " : "") + words.onward + ". With that the flight comes to " +
                           ChangeText(flight.credits) + ".";
    }
    if (flight.jumps > 0)
        words.jumps = FormatNumber(flight.jumps) + (flight.jumps == 1 ? " jump" : " jumps");
    words.chapters = Telling(*this, flight).Chapters();
    return words;
}

std::vector<Purpose> PurposesOf(const Ledger& ledger)
{
    std::vector<Purpose> purposes = {
        {"Goods sold", "Commodities, at the listed prices.", ledger.goodsEarned, ledger.guessed.goodsEarned},
        {"Goods bought", "Commodities, at the listed prices.", ledger.goodsSpent, ledger.guessed.goodsSpent},
        {"Mission pay", "Missions of the job board whose pay the saves tell.", ledger.missions},
        {"Other income", "Income the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name.", ledger.otherIncome, ledger.guessed.otherIncome},
        {"Other costs", "Costs the saves cannot break down: usually repairs, and supplies bought and used up on the way.", ledger.otherCosts, ledger.guessed.otherCosts},
        {"Ships", "New ships, less what the old ones fetched.", ledger.ships, ledger.guessed.ships},
        {"Equipment", "Guns, shields, engines and the like: what was bought, less what was sold.", ledger.equipment, ledger.guessed.equipment},
        {"Ammunition and kits", "Ammunition, repair kits and shield batteries: what was bought, less what was sold.", ledger.supplies, ledger.guessed.supplies},
    };
    purposes.erase(std::remove_if(purposes.begin(), purposes.end(), [](const Purpose& purpose) { return purpose.credits == 0.0; }), purposes.end());
    std::stable_sort(purposes.begin(), purposes.end(), [](const Purpose& a, const Purpose& b) {
        if ((a.credits > 0.0) != (b.credits > 0.0))
            return a.credits > 0.0;
        return std::fabs(a.credits) > std::fabs(b.credits);
    });
    return purposes;
}

}  // namespace fl
