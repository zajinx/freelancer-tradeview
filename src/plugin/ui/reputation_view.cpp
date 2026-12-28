#include "reputation_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>

#include "fldata/doubles.h"
#include "fldata/format.h"
#include "fldata/ini_reader.h"

namespace tv::ui::rep {
namespace {

size_t At(int i) { return static_cast<size_t>(i); }

std::string Print(const char* format, double value)
{
    char text[48];
    _snprintf_s(text, sizeof(text), _TRUNCATE, format, value);
    return text;
}

const char* Word(fl::Attitude attitude)
{
    return attitude == fl::Attitude::Hostile ? "hostile" : attitude == fl::Attitude::Friendly ? "friendly" : "neutral";
}

// "Gold", "Gold and Water", "Gold and 2 other goods"
std::string Few(const std::vector<int>& list, const std::vector<std::string>& names, const char* others)
{
    if (list.empty())
        return std::string();
    std::string text = names[At(list[0])];
    if (list.size() == 2)
        text += " and " + names[At(list[1])];
    else if (list.size() > 2)
        text += " and " + std::to_string(list.size() - 1) + " other " + others;
    return text;
}

// "About one job", "About 12 jobs"
std::string Count(int number, const char* what)
{
    return "About " + (number == 1 ? std::string("one ") + what : fl::FormatNumber(number) + " " + what + "s");
}

// "Sold at 14 bases, none of which you have found yet."
std::string NotFoundAt(const char* begins, int places, const char* place, const char* found)
{
    if (places == 1)
        return std::string(begins) + " one " + place + ", which you have not " + found + " yet.";
    return std::string(begins) + " " + std::to_string(places) + " " + place + "s, none of which you have " + found + " yet.";
}

class Words {
public:
    Words(const fl::Index& index, const std::vector<std::string>& names, const fl::Situation& pilot, const fl::RepPlan& plan)
        : index_(index), names_(names), pilot_(pilot), plan_(plan)
    {
    }

    Way Bribe(const fl::RepWay& way) const
    {
        const bool own = way.with == plan_.faction;
        Way words = Begin(way, own ? "Bribe" : "Bribe for " + Name(way.with));
        switch (way.state) {
        case fl::WayState::None:
            words.text = "Nobody sells a bribe for them.";
            return words;
        case fl::WayState::NotFound:
            words.text = NotFoundAt("Sold at", way.unknownPlaces, "base", "found");
            return words;
        case fl::WayState::NotNeeded:
            words.text = "Not needed: a bribe lifts a standing to " + Points(fl::kBribedStanding) + ", and you are " +
                         (Points(way.before) == Points(fl::kBribedStanding) ? "there already." : "past that.");
            return words;
        default:
            break;
        }
        words.gain = Signed(way.Gain());
        words.text = "About " + fl::FormatNumber(words.places.empty() ? 0.0 : words.places[0].cost) + " credits. ";
        const fl::Attitude after = fl::AttitudeAt(way.after);
        if (own) {
            words.text += std::string("Makes them ") + Word(after) + " (" + Points(way.after) + ").";
        } else {
            words.text += "Brings " + Name(plan_.faction) + " to " + Points(way.after);
            if (after == fl::Attitude::Hostile)
                words.text += ", still hostile";
            else if (after == fl::Attitude::Friendly)
                words.text += ", friendly";
            else if (fl::AttitudeAt(way.before) == fl::Attitude::Hostile)
                words.text += ", no longer hostile";
            words.text += ".";
            // The story has set them lower than deeds can, and this bribe is not what brings them back.
            if (way.after - way.before > way.Gain() + 1e-6)
                words.text += " Any first deed does that; after one, this bribe is worth " + words.gain + ".";
        }
        // Not among the notes, which are out of sight until the way is unfolded.
        if (way.with >= 0 && index_.factions.factions[At(way.with)].legality == fl::Legality::Lawful)
            words.text += " The law still scans your hold.";
        words.notes.push_back("The price is worked out from the game's rules; it has not been checked in the game.");
        return words;
    }

    Way Jobs(const fl::RepWay& way) const
    {
        Way words = Begin(way, way.with == plan_.faction ? "Jobs from them" : "Jobs from " + Name(way.with));
        switch (way.state) {
        case fl::WayState::None:
            words.text = "They have no jobs to give.";
            return words;
        case fl::WayState::NotFound:
            words.text = NotFoundAt("Given at", way.unknownPlaces, "base", "found");
            return words;
        case fl::WayState::NotNeeded:
            words.text = AtTheLimit() ? "Not needed: their jobs cannot lift it any further." : "By the game's files, their jobs change nothing with them.";
            return words;
        default:
            break;
        }
        words.gain = Signed(way.Gain()) + " each";
        words.text = Until(way, "job");
        return words;
    }

    Way Fight(const fl::RepWay& way) const
    {
        Way words = Begin(way, "Fight " + Name(way.with));
        words.gain = Signed(way.Gain()) + " each";
        if (way.state == fl::WayState::NotFound) {
            words.text = NotFoundAt("They fly in", way.unknownPlaces, "system", "been to");
            return words;
        }
        words.text = Until(way, "ship");
        for (const fl::StandingChange& change : way.others) {
            if (change.faction != way.with)
                continue;
            if (fl::AttitudeAt(change.before) == fl::Attitude::Hostile)
                words.notes.push_back("They are hostile to you already.");
            else if (change.each < 0.0)
                words.caution = "Each ship costs you " + Signed(change.each).substr(1) + " with them." + (words.caution.empty() ? "" : " " + words.caution);
        }
        return words;
    }

    // In place of the fights where there is nobody to fight.
    Way NoFight() const
    {
        Way words;
        words.kind = fl::WayKind::Fight;
        words.title = "Fight";
        words.text = AtTheLimit() ? "Not needed: no ship you destroy lifts it any further." : "There is nobody whose ships they would thank you for destroying.";
        return words;
    }

    bool AtTheLimit() const { return plan_.standing >= fl::kStandingLimit - 1e-6; }

private:
    const std::string& Name(int faction) const
    {
        static const std::string nobody;
        return faction >= 0 && At(faction) < names_.size() ? names_[At(faction)] : nobody;
    }

    Way Begin(const fl::RepWay& way, std::string title) const
    {
        Way words;
        words.kind = way.kind;
        words.with = way.with;
        words.title = std::move(title);
        if (way.state == fl::WayState::None || way.state == fl::WayState::NotNeeded)
            return words;
        for (const fl::StandingChange& change : way.others)
            words.effects.push_back(EffectOf(change));
        if (way.state == fl::WayState::NotFound)
            return words;
        words.state = way.state == fl::WayState::Open ? Way::State::Open : Way::State::Blocked;
        for (const fl::RepPlace& place : way.places)
            words.places.push_back(PlaceOf(way, place));
        if (std::any_of(way.places.begin(), way.places.end(), [](const fl::RepPlace& place) { return place.person && !place.staff; }))
            words.notes.push_back("Visitors come and go: they may not be in the bar every time.");
        const char* const kind = way.kind == fl::WayKind::Fight ? "system" : "base";
        if (way.morePlaces > 0)
            words.more = std::to_string(way.morePlaces) + " more " + kind + (way.morePlaces == 1 ? "" : "s") + " you know";
        if (way.unknownPlaces > 0)
            words.more += (words.more.empty() ? "" : "; ") + std::to_string(way.unknownPlaces) + (words.more.empty() ? " more you have not found yet" : " you have not found yet");
        if (!words.more.empty())
            words.more += ".";
        words.caution = WhoTurnsHostile(way);
        return words;
    }

    std::string WhoTurnsHostile(const fl::RepWay& way) const
    {
        std::vector<int> turned;
        for (const fl::StandingChange& change : way.others)
            if (fl::AttitudeAt(change.before) != fl::Attitude::Hostile && fl::AttitudeAt(change.after) == fl::Attitude::Hostile)
                turned.push_back(change.faction);
        return turned.empty() ? std::string() : "Makes " + Few(turned, names_, "factions") + " hostile.";
    }

    Effect EffectOf(const fl::StandingChange& change) const
    {
        Effect effect;
        effect.faction = change.faction;
        effect.name = Name(change.faction);
        effect.by = change.Change();
        effect.change = Signed(effect.by);
        effect.attitude = fl::AttitudeAt(change.after);
        effect.after = Points(change.after);
        if (effect.attitude != fl::AttitudeAt(change.before))
            effect.after += std::string(" ") + Word(effect.attitude);
        return effect;
    }

    std::string Until(const fl::RepWay& way, const char* what) const
    {
        if (way.untilFriendly == 0)
            return std::string("They are friendly already; every ") + what + " adds a little.";
        std::string text;
        if (way.untilNeutral > 0)
            text = Count(way.untilNeutral, what) + " until no longer hostile";
        if (way.untilFriendly > 0)
            text += text.empty() ? Count(way.untilFriendly, what) + " until friendly" : ", " + fl::FormatNumber(way.untilFriendly) + " until friendly";
        return text.empty() ? "It never gets there by this alone." : text + ".";
    }

    Place PlaceOf(const fl::RepWay& way, const fl::RepPlace& place) const
    {
        Place words;
        words.system = place.system;
        words.base = place.base;
        const std::string& system = index_.systemNames[At(place.system)];
        words.name = place.base >= 0 ? index_.baseNames[At(place.base)] : "In " + system;
        if (place.base >= 0)
            words.where = system;
        words.cost = place.cost;
        bool noWay = false;
        for (const fl::Hurdle& hurdle : place.first)
            noWay = noWay || hurdle.need == fl::Need::WayThere;
        if (place.base >= 0 && place.base == pilot_.base)
            words.distance = "you are here";
        else if (place.jumps == 0)
            words.distance = place.base >= 0 ? "this system" : "you are here";
        else if (place.jumps > 0)
            words.distance = std::to_string(place.jumps) + (place.jumps == 1 ? " jump" : " jumps");
        else if (noWay)
            words.distance = "no way open";
        if (way.kind != fl::WayKind::Fight)
            words.who = WhoAt(place);
        AddHurdles(way, place, &words);
        return words;
    }

    // Who to look for.
    std::string WhoAt(const fl::RepPlace& place) const
    {
        if (!place.person)
            return "On the job board, when any of theirs are up.";
        std::string name = place.idsPerson != 0 && index_.resources != nullptr ? index_.resources->Name(place.idsPerson) : std::string();
        name.erase(0, name.find_last_of('\n') + 1);  // the game has some on two lines, their faction on the first
        const std::string room = fl::EqualsNoCase(place.room, "bar") ? " in the bar" : fl::EqualsNoCase(place.room, "trader") ? " at the trader's" : " on the base";
        if (place.staff)
            return "Ask " + (name.empty() ? "the staff" : name) + room + ", who " + (name.empty() ? "are" : "is") + " always there.";
        return "Ask " + (name.empty() ? "a visitor" : name) + " (" + Name(place.personFaction) + ")" + room + ".";
    }

    // "better than -0.20 with them", and where the pilot stands now: in as many figures as it takes to
    // tell the two apart.
    std::string Needed(const fl::Hurdle& hurdle, bool orEqual, const char* what) const
    {
        const std::string needed = Points(hurdle.needed);
        std::string now = Points(hurdle.now);
        if (now == needed)
            now = Print("%.3f", hurdle.now);
        // It is short of the mark, by however little.
        if (hurdle.now < hurdle.needed && std::atof(now.c_str()) >= hurdle.needed)
            now = Print("%.3f", std::floor(fl::Times(hurdle.now, 1000.0)) / 1000.0);
        return (orEqual ? needed + " or better with " : "better than " + needed + " with ") + (hurdle.faction == plan_.faction ? "them" : Name(hurdle.faction)) + what +
               " (now " + now + ").";
    }

    void AddHurdles(const fl::RepWay& way, const fl::RepPlace& place, Place* words) const
    {
        for (const fl::Hurdle& hurdle : place.first) {
            Hurdle one;
            const bool person = place.person;  // who talks to a pilot at 0; a job board asks for less
            switch (hurdle.need) {
            case fl::Need::WayThere:
                one.text = "a way there; none that you know is open.";
                break;
            case fl::Need::OwnerNotHostile: {
                // Where the same faction has to be won over further still, that says it all.
                const bool more = std::any_of(place.first.begin(), place.first.end(), [&hurdle](const fl::Hurdle& other) {
                    return other.need != hurdle.need && other.faction == hurdle.faction && other.needed > hurdle.needed;
                });
                if (more)
                    continue;
                one.text = Needed(hurdle, false, " to dock there");
                break;
            }
            case fl::Need::ClosedByStory:
                one.text = "wait; it is closed by the story for now.";
                break;
            case fl::Need::SellerWilling:
                one.text = Needed(hurdle, true, ", whose visitor sells it");
                break;
            case fl::Need::JobStanding:
                one.text = Needed(hurdle, person, "");
                break;
            case fl::Need::LaterInStory:
                one.text = "get further in the story; their jobs there are too hard for now.";
                break;
            case fl::Need::StoryMission:
                one.text = way.kind == fl::WayKind::Fight ? "finish the story mission you have accepted; until then no ship you destroy counts."
                                                          : "finish the story mission you have accepted; until then nobody gives you a job.";
                break;
            case fl::Need::Credits:
                one.text = fl::FormatNumber(std::ceil(hurdle.needed - hurdle.now)) + " more credits (you have " + fl::FormatNumber(std::floor(hurdle.now)) + ").";
                break;
            }
            one.text = (words->first.empty() ? "First: " : "Also: ") + one.text;
            one.faction = hurdle.faction == plan_.faction ? -1 : hurdle.faction;
            words->first.push_back(std::move(one));
        }
    }

    const fl::Index& index_;
    const std::vector<std::string>& names_;
    const fl::Situation& pilot_;
    const fl::RepPlan& plan_;
};

}  // namespace

const char* const kGroundRules[] = {
    "Hostile from -0.60 down, friendly from 0.60 up: these two marks are in the game's own code. They have not been tried out in flight.",
    "What a bribe costs and does comes from studies of the game's code. It has not been confirmed in the game.",
    "Visitors in a bar and jobs on a board are drawn anew for each visit: they may not be there every time.",
    "The story can set a standing outright, and can close bases. Those it has closed are marked here; what it does next cannot be foreseen.",
    "How many jobs or ships it takes counts that one thing alone, with nothing else moving the standing meanwhile.",
    "Factions are named here even if you have not met them yet.",
};
const int kGroundRulesCount = static_cast<int>(std::size(kGroundRules));

std::string Points(double standing)
{
    const auto rightSide = [standing](const std::string& text) { return fl::AttitudeAt(std::atof(text.c_str())) == fl::AttitudeAt(standing); };
    const std::string text = Print("%.2f", standing);
    if (rightSide(text))
        return text == "-0.00" ? "0.00" : text;
    // A hair from the mark: one figure more, and where even that rounds to the mark, not rounded.
    const std::string finer = Print("%.3f", standing);
    return rightSide(finer) ? finer : Print("%.3f", std::trunc(fl::Times(standing, 1000.0)) / 1000.0);
}

std::string Signed(double change)
{
    const double size = std::fabs(change);
    return Print(size >= 0.0995 ? "%+.2f" : size >= 0.00995 ? "%+.3f" : "%+.4f", change);
}

std::string SignedShort(double change)
{
    const double size = std::fabs(change);
    if (size < 0.00005)
        return std::string();
    return Print(size >= 0.00995 ? "%+.2f" : size >= 0.00095 ? "%+.3f" : "%+.4f", change);
}

std::string TimeText(double seconds)
{
    const double minutes = std::floor((seconds > 0.0 && seconds < 1e12 ? seconds : 0.0) / 60.0);
    const long long hours = static_cast<long long>(minutes / 60.0);
    const int rest = static_cast<int>(minutes - static_cast<double>(hours) * 60.0);
    char text[48];
    if (hours > 0)
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%lld h %02d min", hours, rest);
    else
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%d min", rest);
    return text;
}

std::vector<std::string> NamesApart(const fl::Index& index)
{
    std::vector<std::string> names = index.factionNames;
    std::map<std::string, int> seen;
    for (std::string& name : names) {
        if (name.empty()) {
            name = fl::kUnknownFaction;
            continue;
        }
        const int times = ++seen[fl::ToLower(name)];
        if (times > 1)
            name += " (" + std::to_string(times) + ")";
    }
    return names;
}

Since SinceTheSaveBefore(const data::History* history, int faction)
{
    Since since;
    if (history == nullptr || faction < 0 || At(faction) >= history->standing.size() || history->line.size() < 2)
        return since;
    const std::vector<double>& standing = history->standing[At(faction)];
    if (standing.size() != history->line.size())
        return since;
    // Saving by hand right after the game has saved by itself leaves two of the same moment: what is
    // asked for is the last one from before it.
    const double now = history->moments[At(history->line.back())].secondsPlayed;
    for (size_t i = history->line.size() - 1; i-- > 0;) {
        if (now - history->moments[At(history->line[i])].secondsPlayed < 60.0)
            continue;
        since.known = true;
        since.change = standing.back() - standing[i];
        since.before = history->line[i];
        break;
    }
    return since;
}

std::vector<Row> MakeRows(const fl::Index& index, const std::vector<std::string>& names, const fl::Situation& pilot, const data::History* history,
                          int picked, const std::string& filter, SortBy by, bool descending)
{
    const std::string needle = fl::ToLower(filter);
    std::vector<Row> rows;
    for (size_t i = 0; i < index.factions.factions.size() && i < names.size(); ++i) {
        const std::string& nickname = index.factions.factions[i].nickname;
        const int faction = static_cast<int>(i);
        const bool listed = pilot.standing.count(fl::ToLower(nickname)) != 0;
        if (index.factionNames[i].empty() || (faction != picked && (!listed || index.factions.factions[i].story)))
            continue;
        if (!needle.empty() && fl::ToLower(names[i]).find(needle) == std::string::npos)
            continue;
        Row row;
        row.faction = faction;
        row.name = names[i];
        row.standing = pilot.Standing(nickname);
        row.attitude = fl::AttitudeAt(row.standing);
        row.listed = listed;
        row.since = SinceTheSaveBefore(history, faction);
        rows.push_back(std::move(row));
    }
    std::stable_sort(rows.begin(), rows.end(), [by, descending](const Row& a, const Row& b) {
        const double x = by == SortBy::Standing ? a.standing : by == SortBy::Change ? a.since.change : 0.0;
        const double y = by == SortBy::Standing ? b.standing : by == SortBy::Change ? b.since.change : 0.0;
        if (x != y)
            return descending ? x > y : x < y;
        return by == SortBy::Name && descending ? fl::LessNoCase(b.name, a.name) : fl::LessNoCase(a.name, b.name);
    });
    return rows;
}

std::string StakeText(const fl::Index& index, const std::vector<std::string>& names, const fl::Stake& stake, const fl::Situation& pilot)
{
    const std::string goods = Few(stake.goods, index.goodNames, "goods");
    const std::string where = Few(stake.markets, index.baseNames, "bases");
    const std::string who = (index.factionNames[At(stake.faction)].empty() ? fl::FactionInWords(index, stake.faction, true) : names[At(stake.faction)]) + " (" + Points(stake.standing) + "): ";
    if (stake.nearHostile) {
        const std::string first = stake.shipsToHostile > 0
                                      ? "destroy " + (stake.shipsToHostile == 1 ? std::string("one") : fl::FormatNumber(stake.shipsToHostile)) + " more of their ships, by estimate, and they"
                                      : std::string("close to hostile, and then they");
        return who + first + " shut you out of " +
               (where.empty() ? Few(stake.bases, index.baseNames, "bases you know") : where + ", where your " + goods + (stake.goods.size() == 1 ? " is" : " are") + " traded") + ".";
    }
    if (stake.attitude != fl::Attitude::Hostile)
        return who + Word(stake.attitude) + ", and they trade in your " + goods + " at " + where + ".";
    if (std::find(stake.markets.begin(), stake.markets.end(), pilot.base) != stake.markets.end())
        return who + "hostile, and they trade in your " + goods + " at " + index.baseNames[At(pilot.base)] + ", where you are docked.";
    return who + "hostile, so you cannot dock at " + where + " to trade your " + goods + ".";
}

Page MakePage(const fl::Index& index, const fl::RepRules& rules, const std::vector<std::string>& names, const fl::Situation& pilot,
              const fl::Known* known, int faction)
{
    Page page;
    fl::RepQuery query;
    query.faction = faction;
    query.pilot = &pilot;
    query.known = known;
    const fl::RepPlan plan = fl::PlanStanding(index, rules, query);
    if (plan.faction < 0)
        return page;
    const Words words(index, names, pilot, plan);
    page.faction = faction;
    page.name = names[At(faction)];
    page.standing = plan.standing;
    page.attitude = plan.attitude;
    page.listed = pilot.standing.count(fl::ToLower(index.factions.factions[At(faction)].nickname)) != 0;
    page.bribe = words.Bribe(plan.bribe);
    page.jobs = words.Jobs(plan.jobs);
    for (const fl::RepWay& way : plan.fights)
        page.fights.push_back(words.Fight(way));
    if (page.fights.empty())
        page.fights.push_back(words.NoFight());
    for (const fl::RepWay& way : plan.detours)
        page.detours.push_back(way.kind == fl::WayKind::Bribe ? words.Bribe(way) : words.Jobs(way));
    page.moreFights = plan.moreFights;
    page.moreDetours = plan.moreDetours;

    bool open = false, blocked = false, unknown = false;
    const auto look = [&](const fl::RepWay& way) {
        open = open || way.state == fl::WayState::Open;
        blocked = blocked || way.state == fl::WayState::Blocked;
        unknown = unknown || way.state == fl::WayState::NotFound;
    };
    look(plan.bribe);
    look(plan.jobs);
    for (const fl::RepWay& way : plan.fights)
        look(way);
    for (const fl::RepWay& way : plan.detours)
        look(way);
    if (words.AtTheLimit()) {
        page.verdict = "As good as it gets: nothing you do lifts a standing past " + Points(fl::kStandingLimit) + ".";
        if (plan.standing > fl::kStandingLimit + 1e-6)  // set by the story
            page.verdict += " The next thing you do that moves it brings it back down to that.";
    } else if (!open && blocked)
        page.verdict = "Nothing you can do right now; below is what has to come first.";
    else if (!open)
        page.verdict = unknown ? "You know of no way to raise it yet." : "By the game's files there is no way to raise it.";
    return page;
}

bool Usable(const fl::RepRules& rules)
{
    return !rules.bases.empty() || std::any_of(rules.effects.begin(), rules.effects.end(), [](const fl::RepEffects& effects) { return effects.known; });
}

Chart MakeChart(const data::History& history, int faction, const fl::DrawBox& area, int timeMarks)
{
    Chart chart;
    const auto height = [&area](double standing) {
        return area.top + area.Height() * static_cast<float>((1.0 - std::clamp(standing, -1.0, 1.0)) * 0.5);
    };
    chart.friendly = height(fl::kBribedStanding);
    chart.zero = height(0.0);
    chart.hostile = height(fl::kHostileStanding);
    if (faction < 0 || At(faction) >= history.standing.size() || history.standing[At(faction)].size() != history.line.size())
        return chart;
    std::vector<fl::ChartSave> saves;
    for (const int moment : history.line)
        saves.push_back({history.moments[At(moment)].secondsPlayed, 0.0, 0});
    const fl::CreditsChart time = fl::MakeCreditsChart(saves, area, timeMarks, 1);  // for its axis of time, which is the Log's
    chart.seconds = time.seconds;
    chart.secondsStep = time.secondsStep;
    for (size_t i = 0; i < time.points.size(); ++i)
        chart.points.push_back({time.points[i].x, height(history.standing[At(faction)][i])});
    return chart;
}

float RoomForName(const Chart& chart, const fl::DrawBox& area, float width, float top, float bottom, float inset)
{
    const auto free = [&](float left) {
        const float from = left - inset, to = left + width + inset;
        for (size_t i = 0; i < chart.points.size(); ++i) {
            const fl::DrawPoint &a = chart.points[i > 0 ? i - 1 : 0], &b = chart.points[i];
            if (b.x < from || a.x > to)
                continue;
            // The part of the line that is above or below the word, and how high it runs there.
            const auto at = [&](float x) { return b.x > a.x ? a.y + (b.y - a.y) * (std::clamp(x, a.x, b.x) - a.x) / (b.x - a.x) : b.y; };
            const float y = at(from), z = at(to);
            if (std::max(y, z) >= top && std::min(y, z) <= bottom)
                return false;
        }
        return true;
    };
    for (const float left : {area.left + inset, area.right - inset - width, (area.left + area.right - width) * 0.5f})
        if (free(left))
            return left;
    return -1.0f;
}

}  // namespace tv::ui::rep
