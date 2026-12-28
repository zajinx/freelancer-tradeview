#include "exposure.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>

#include "access.h"
#include "doubles.h"
#include "ini_reader.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

constexpr double kRollSeconds = 3.0;   // how often a zone rolls for another group of ships
constexpr double kPi = 3.14159265358979323846;

// --- geometry -----------------------------------------------------------------------------------------

SpacePoint operator+(const SpacePoint& a, const SpacePoint& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
SpacePoint operator-(const SpacePoint& a, const SpacePoint& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
SpacePoint operator*(const SpacePoint& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double Dot(const SpacePoint& a, const SpacePoint& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double Length(const SpacePoint& a) { return std::sqrt(Dot(a, a)); }

double DistanceToLine(const SpacePoint& p, const SpacePoint& from, const SpacePoint& to)
{
    const SpacePoint along = to - from;
    const double length2 = Dot(along, along);
    const double t = length2 > 0.0 ? std::clamp(Dot(p - from, along) / length2, 0.0, 1.0) : 0.0;
    return Length(p - (from + along * t));
}

// A part of a straight flight, as fractions of its length. Empty while from > to.
struct Part {
    double from = 1.0, to = 0.0;
    bool Any() const { return from < to; }
    void Cover(double a, double b)
    {
        if (!(a < b)) return;
        if (!Any()) { from = a; to = b; return; }
        from = std::min(from, a);
        to = std::max(to, b);
    }
};

// Where |offset + t * step| is at most `reach`: false if nowhere.
bool Within(const SpacePoint& offset, const SpacePoint& step, double reach, double* from, double* to)
{
    const double a = Dot(step, step), b = 2.0 * Dot(offset, step), c = Dot(offset, offset) - reach * reach;
    if (a < 1e-9) {
        *from = -std::numeric_limits<double>::infinity();
        *to = std::numeric_limits<double>::infinity();
        return c <= 0.0;
    }
    const double inside = b * b - 4.0 * a * c;
    if (inside <= 0.0)
        return false;
    const double root = std::sqrt(inside);
    *from = (-b - root) / (2.0 * a);
    *to = (-b + root) / (2.0 * a);
    return true;
}

// The part of a flight that is within reach of a line. The space around a line has no hollows, so
// there is only ever one such part: what lies beside the line, and what is round either end.
Part Beside(const SpacePoint& start, const SpacePoint& end, const SpacePoint& from, const SpacePoint& to, double reach)
{
    const SpacePoint step = end - start, along = to - from;
    Part part;
    double a, b;
    if (Within(start - from, step, reach, &a, &b)) part.Cover(a, b);
    if (Within(start - to, step, reach, &a, &b)) part.Cover(a, b);
    const double length = Length(along);
    if (length > 0.0) {
        const SpacePoint axis = along * (1.0 / length);
        const SpacePoint offset = start - from;
        const double at = Dot(offset, axis), rate = Dot(step, axis);
        if (Within(offset - axis * at, step - axis * rate, reach, &a, &b)) {
            if (std::fabs(rate) < 1e-9) {
                if (at >= 0.0 && at <= length) part.Cover(a, b);
            } else {
                const double enter = (rate > 0.0 ? -at : length - at) / rate, leave = (rate > 0.0 ? length - at : -at) / rate;
                part.Cover(std::max(a, enter), std::min(b, leave));
            }
        }
    }
    part.from = std::max(part.from, 0.0);
    part.to = std::min(part.to, 1.0);
    return part;
}

// How the game turns a thing: rotate = pitch, yaw, roll in degrees. The columns are where the
// thing's own x, y and z end up.
struct Turn {
    SpacePoint x{1.0, 0.0, 0.0}, y{0.0, 1.0, 0.0}, z{0.0, 0.0, 1.0};
};

Turn MakeTurn(double pitch, double yaw, double roll)
{
    const double sp = std::sin(pitch * kPi / 180.0), cp = std::cos(pitch * kPi / 180.0);
    const double sy = std::sin(yaw * kPi / 180.0), cy = std::cos(yaw * kPi / 180.0);
    const double sr = std::sin(roll * kPi / 180.0), cr = std::cos(roll * kPi / 180.0);
    Turn turn;
    turn.x = {cy * cr, cy * sr, -sy};
    turn.y = {sp * sy * cr - cp * sr, sp * sy * sr + cp * cr, sp * cy};
    turn.z = {cp * sy * cr + sp * sr, cp * sy * sr - sp * cr, cp * cy};
    return turn;
}

SpacePoint PointFrom(const IniSection& section, std::string_view key)
{
    const IniEntry* entry = section.Find(key);
    return entry != nullptr ? SpacePoint{entry->Num(0), entry->Num(1), entry->Num(2)} : SpacePoint{};
}

Turn TurnFrom(const IniSection& section)
{
    const SpacePoint degrees = PointFrom(section, "rotate");
    return MakeTurn(degrees.x, degrees.y, degrees.z);
}

// A zone that does something to a ship: a star, a planet, a cloud. Not all do damage: one that only blinds
// the scanners still keeps a larger one from doing any (exposure.h).
struct Deadly {
    enum class Shape { Ball, Tube, Box };  // a ball may be longer in some directions; a tube stands on its y
    Shape shape = Shape::Ball;
    SpacePoint at;
    Turn turn;
    SpacePoint size;      // from the middle to the edge
    double damage = 0.0;  // to the ship, each second
    double radius = 0.0;  // how large the game takes it to be: that of the ball round it

    // The part of a flight that is in it.
    Part Crossed(const SpacePoint& from, const SpacePoint& to) const
    {
        const SpacePoint a = Inside(from), step = Inside(to) - a;
        double enter = -std::numeric_limits<double>::infinity(), leave = std::numeric_limits<double>::infinity();
        const auto between = [&](double start, double rate) {  // where start + t * rate is from -1 to 1
            if (std::fabs(rate) < 1e-12) {
                if (std::fabs(start) > 1.0)
                    leave = -std::numeric_limits<double>::infinity();
                return;
            }
            const double one = (-1.0 - start) / rate, other = (1.0 - start) / rate;
            enter = std::max(enter, std::min(one, other));
            leave = std::min(leave, std::max(one, other));
        };
        if (shape == Shape::Box) {
            between(a.x, step.x);
            between(a.z, step.z);
        }
        if (shape != Shape::Ball)
            between(a.y, step.y);
        if (shape != Shape::Box) {
            const double high = shape == Shape::Ball ? 1.0 : 0.0;
            double first = 0.0, last = 0.0;
            if (!Within({a.x, a.y * high, a.z}, {step.x, step.y * high, step.z}, 1.0, &first, &last))
                return Part();
            enter = std::max(enter, first);
            leave = std::min(leave, last);
        }
        Part part;
        part.Cover(std::max(enter, 0.0), std::min(leave, 1.0));
        return part;
    }

private:
    SpacePoint Inside(const SpacePoint& p) const
    {
        const SpacePoint offset = p - at;
        return {Dot(offset, turn.x) / size.x, Dot(offset, turn.y) / size.y, Dot(offset, turn.z) / size.z};
    }
};

bool ReadDeadly(const IniSection& zone, Deadly* out)
{
    const IniEntry* size = zone.Find("size");
    out->damage = std::max(zone.Num("damage"), 0.0);
    // A drag does not count: Common.dll 0x0633AD10 asks for one below 1, and its reader (0x06337A41) makes 1 of any such.
    if (size == nullptr || !(out->damage > 0.0 || zone.Num("interference") > 0.0))
        return false;
    out->at = PointFrom(zone, "pos");
    out->turn = TurnFrom(zone);
    const double first = size->Num(0);
    if (EqualsNoCase(zone.Str("shape"), "SPHERE")) {
        out->size = {first, first, first};
        out->radius = first;
    } else if (EqualsNoCase(zone.Str("shape"), "ELLIPSOID")) {
        out->size = {first, size->Num(1, first), size->Num(2, first)};
        out->radius = std::max({out->size.x, out->size.y, out->size.z});
    } else if (EqualsNoCase(zone.Str("shape"), "CYLINDER")) {
        out->shape = Deadly::Shape::Tube;  // "radius, height"
        out->size = {first, Times(size->Num(1), 0.5), first};
        out->radius = Length({first, out->size.y, 0.0});
    } else if (EqualsNoCase(zone.Str("shape"), "BOX")) {
        out->shape = Deadly::Shape::Box;   // its whole lengths
        out->size = {first / 2.0, Times(size->Num(1), 0.5), Times(size->Num(2), 0.5)};
        out->radius = Length(out->size);
    } else {
        // A ring ("outer radius, inner radius, height"), if there ever is one: the ball that holds it.
        out->radius = Length({first, Times(size->Num(2), 0.5), 0.0});
        out->size = {out->radius, out->radius, out->radius};
    }
    return out->size.x > 0.0 && out->size.y > 0.0 && out->size.z > 0.0;
}

// --- reading --------------------------------------------------------------------------------------------

fs::path DataFile(const fs::path& dataDir, std::string_view relative)
{
    std::wstring wide;
    for (const char c : relative)
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return (dataDir / fs::path(wide)).lexically_normal();
}

// Whether the ships of an encounter fly a patrol path, by the encounter file's path. Each file is
// read once however many systems name it.
enum class Flies { Elsewhere, PatrolPath, NobodyKnows };
class Encounters {
public:
    Encounters(const fs::path& dataDir, std::vector<std::string>* warnings) : dataDir_(dataDir), warnings_(warnings) {}

    Flies How(std::string_view file)
    {
        const auto added = known_.emplace(ToLower(file), Flies::Elsewhere);
        if (!added.second)
            return added.first->second;
        IniFile ini;
        std::string error;
        const fs::path path = DataFile(dataDir_, file);
        if (!LoadIni(path, &ini, &error)) {
            warnings_->push_back(WithoutFolder(error, path));
            return added.first->second = Flies::NobodyKnows;
        }
        for (const IniSection& section : ini.sections)
            if (section.Is("EncounterFormation") && EqualsNoCase(section.Str("behavior"), "patrol_path"))
                added.first->second = Flies::PatrolPath;
        return added.first->second;
    }

private:
    fs::path dataDir_;
    std::vector<std::string>* warnings_;
    std::unordered_map<std::string, Flies> known_;
};

// Whose patrols a zone puts out. The groups are drawn by the encounters' numbers, which are weights
// (exposure.h), and then the faction by the weights below the encounter. *unread: some of them may be
// patrols, but the file that would say so is missing.
std::vector<PatrolStretch::Share> SharesOf(const IniSection& zone, const std::unordered_map<std::string, Flies>& patrols,
                                           const std::unordered_map<std::string, int>& factions, bool* unread)
{
    struct Group {
        double weight = 0.0, weights = 0.0;  // its own, and those of its factions together
        Flies flies = Flies::Elsewhere;
        std::vector<PatrolStretch::Share> shares;
    };
    std::vector<Group> groups;
    double all = 0.0;
    for (const IniEntry& entry : zone.entries) {
        if (EqualsNoCase(entry.key, "encounter")) {
            Group group;
            group.weight = std::max(0.0, entry.Num(2));
            const auto known = patrols.find(ToLower(entry.Str()));
            if (known != patrols.end())
                group.flies = known->second;
            all += group.weight;
            groups.push_back(std::move(group));
        } else if (EqualsNoCase(entry.key, "faction") && !groups.empty() && !entry.Str().empty()) {
            const double weight = std::max(0.0, entry.Num(1, 1.0));
            groups.back().weights += weight;
            const auto faction = factions.find(ToLower(entry.Str()));
            if (faction != factions.end())
                groups.back().shares.push_back({faction->second, weight});
        }
    }
    std::vector<PatrolStretch::Share> shares;
    for (const Group& group : groups) {
        if (group.flies == Flies::Elsewhere || group.weights <= 0.0 || all <= 0.0)
            continue;
        if (group.flies == Flies::NobodyKnows) {
            *unread = *unread || !group.shares.empty();
            continue;
        }
        for (const PatrolStretch::Share& share : group.shares) {
            const double part = group.weight / all * share.part / group.weights;
            const auto there = std::find_if(shares.begin(), shares.end(), [&](const PatrolStretch::Share& s) { return s.faction == share.faction; });
            if (there != shares.end())
                there->part += part;
            else if (part > 0.0)
                shares.push_back({share.faction, part});
        }
    }
    std::sort(shares.begin(), shares.end(), [](const PatrolStretch::Share& a, const PatrolStretch::Share& b) { return a.faction < b.faction; });
    return shares;
}

struct Lane {
    SpacePoint from, to;
    double metres = 0.0;
};

std::vector<Lane> LanesOf(const IniFile& ini)
{
    struct Ring {
        SpacePoint at;
        std::string next;
        bool first = false;
    };
    std::unordered_map<std::string, Ring> rings;
    std::vector<std::string> starts;
    for (const IniSection& section : ini.sections) {
        if (!section.Is("Object") || (section.Str("next_ring").empty() && section.Str("prev_ring").empty()))
            continue;
        const std::string name = ToLower(section.Str("nickname"));
        Ring ring;
        ring.at = PointFrom(section, "pos");
        ring.next = ToLower(section.Str("next_ring"));
        if (section.Str("prev_ring").empty())
            starts.push_back(name);
        rings.emplace(name, std::move(ring));
    }
    std::vector<Lane> lanes;
    for (const std::string& start : starts) {
        const Ring* ring = &rings[start];
        Lane lane;
        lane.from = lane.to = ring->at;
        for (size_t steps = 0; steps < rings.size(); ++steps) {  // no more than there are: a lane that bites its tail ends
            const auto next = rings.find(ring->next);
            if (next == rings.end())
                break;
            lane.metres += Length(next->second.at - ring->at);
            ring = &next->second;
            lane.to = ring->at;
        }
        if (lane.metres > 0.0)
            lanes.push_back(lane);
    }
    return lanes;
}

// --- flights -------------------------------------------------------------------------------------------

struct Hop {
    SpacePoint from, to;
    double metres = 0.0;
    bool lane = false;
};

// The fastest way from one point to another: open flight at cruise speed and trade lanes, which
// are entered at one end and left at the other.
std::vector<Hop> FastestWay(const SpacePoint& from, const SpacePoint& to, const std::vector<Lane>& lanes)
{
    const size_t count = 2 + 2 * lanes.size();  // 0 the start, 1 the end, then the lanes' ends in pairs
    std::vector<SpacePoint> at(count);
    at[0] = from;
    at[1] = to;
    for (size_t i = 0; i < lanes.size(); ++i) {
        at[2 + 2 * i] = lanes[i].from;
        at[3 + 2 * i] = lanes[i].to;
    }
    std::vector<double> seconds(count, std::numeric_limits<double>::infinity());
    std::vector<size_t> before(count, 0);
    std::vector<char> done(count, 0);
    seconds[0] = 0.0;
    for (;;) {
        size_t here = count;
        for (size_t i = 0; i < count; ++i)
            if (!done[i] && (here == count || seconds[i] < seconds[here]))
                here = i;
        if (here == count || here == 1)
            break;
        done[here] = 1;
        for (size_t next = 1; next < count; ++next) {
            if (done[next])
                continue;
            double takes = Length(at[next] - at[here]) / kCruiseMetresPerSecond;
            if (here >= 2 && next == (here ^ 1))
                takes = std::min(takes, lanes[(here - 2) / 2].metres / kLaneMetresPerSecond);
            if (seconds[here] + takes < seconds[next]) {
                seconds[next] = seconds[here] + takes;
                before[next] = here;
            }
        }
    }
    std::vector<Hop> way;
    for (size_t here = 1; here != 0; here = before[here]) {
        Hop hop;
        hop.from = at[before[here]];
        hop.to = at[here];
        hop.lane = before[here] >= 2 && here == (before[here] ^ 1);
        hop.metres = hop.lane ? lanes[(here - 2) / 2].metres : Length(hop.to - hop.from);
        way.push_back(hop);
    }
    std::reverse(way.begin(), way.end());
    return way;
}

std::vector<int> StretchesNear(const SpacePoint& at, const std::vector<PatrolStretch>& stretches)
{
    std::vector<int> near;
    for (size_t i = 0; i < stretches.size(); ++i)
        if (DistanceToLine(at, stretches[i].from, stretches[i].to) <= kScanSearchMetres)
            near.push_back(static_cast<int>(i));
    return near;
}

// What a straight flight through open space costs the ship, as if every zone were as bad at its edge as in
// its middle, and whether it runs through a star or a planet. A flight that begins or ends in one of those
// goes to the planet or comes from it: it has no choice, and is no danger to speak of.
// Any other star in the way is flown round, and all that time the ship is in what lies around it. That
// counts, for the longer way close along the star: too much rather than too little.
void Wear(const Hop& hop, const std::vector<Deadly>& deadly, Passage* flight)
{
    struct Stay {
        const Deadly* zone;
        Part part;
        bool atEnd;
    };
    std::vector<Stay> stays;
    std::vector<double> cuts;
    for (const Deadly& zone : deadly) {
        const Part part = zone.Crossed(hop.from, hop.to);
        if (!part.Any())
            continue;
        const bool atEnd = part.from <= 0.0 || part.to >= 1.0;
        flight->danger = flight->danger || (zone.damage >= kStarDamage && !atEnd);
        stays.push_back({&zone, part, atEnd});
        cuts.push_back(part.from);
        cuts.push_back(part.to);
    }
    std::sort(cuts.begin(), cuts.end());
    for (size_t c = 1; c < cuts.size(); ++c) {
        const double middle = (cuts[c] + cuts[c - 1]) / 2.0;
        const Stay* counts = nullptr;  // the smallest there; of two that are as large the first in the file
        const Stay* round = nullptr;   // the widest star there that has to be flown round
        for (const Stay& stay : stays) {
            if (!(stay.part.from < middle && middle < stay.part.to))
                continue;
            if (stay.zone->damage >= kStarDamage && !stay.atEnd) {
                if (round == nullptr || stay.zone->radius > round->zone->radius)
                    round = &stay;
            } else if (counts == nullptr || stay.zone->radius < counts->zone->radius) {
                counts = &stay;
            }
        }
        if (counts == nullptr || counts->zone->damage >= kStarDamage)
            continue;
        double metres = (cuts[c] - cuts[c - 1]) * hop.metres;
        if (round != nullptr) {
            // Through the middle of a ball the way round is half a circle, pi/2 times the way through. For a line that
            // takes the part x of its width it is asin(x)/x times that, and never more than this.
            const double x = std::min((round->part.to - round->part.from) * hop.metres / (2.0 * round->zone->radius), 1.0);
            metres *= 1.0 + (kPi / 2.0 - 1.0) * x * x;
        }
        const double lost = metres / kCruiseMetresPerSecond * counts->zone->damage;
        flight->hullDamage += lost;
        if (counts->atEnd)
            flight->hullAtEnds += lost;
    }
}

Passage Measure(const std::vector<Hop>& way, const Spot& start, const std::vector<PatrolStretch>& stretches, const std::vector<Deadly>& deadly)
{
    Passage flight;
    if (!start.stretches.empty())
        flight.stops.push_back({false, start.stretches});
    for (const Hop& hop : way) {
        if (hop.lane) {
            flight.laneMetres += hop.metres;
            std::vector<int> near = StretchesNear(hop.to, stretches);
            if (!near.empty())
                flight.stops.push_back({true, std::move(near)});
            continue;
        }
        flight.openMetres += hop.metres;
        Wear(hop, deadly, &flight);

        std::vector<std::pair<int, Part>> parts;
        std::vector<double> cuts;
        for (size_t i = 0; i < stretches.size(); ++i) {
            const Part part = Beside(hop.from, hop.to, stretches[i].from, stretches[i].to, kScanSearchMetres);
            if (!part.Any())
                continue;
            parts.push_back({static_cast<int>(i), part});
            cuts.push_back(part.from);
            cuts.push_back(part.to);
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t c = 1; c < cuts.size(); ++c) {
            Passage::Open open;
            open.metres = (cuts[c] - cuts[c - 1]) * hop.metres;
            if (open.metres < 0.01)
                continue;
            const double middle = (cuts[c] + cuts[c - 1]) / 2.0;
            for (const std::pair<int, Part>& part : parts)
                if (part.second.from <= middle && middle <= part.second.to)
                    open.stretches.push_back(part.first);
            if (!open.stretches.empty())
                flight.open.push_back(std::move(open));
        }
    }
    return flight;
}

// --- one system ------------------------------------------------------------------------------------------

class Reader {
public:
    Reader(const Index& index, PatrolMap* out) : index_(index), out_(out), encounters_(index.files.dataDir, &out->warnings)
    {
        const std::vector<Faction>& factions = index.factions.factions;
        for (size_t i = 0; i < factions.size(); ++i)
            if (!factions[i].scansFor.empty())
                scanning_.emplace(ToLower(factions[i].nickname), static_cast<int>(i));
        IniFile ini;
        std::string error;
        for (const fs::path& file : index.files.solar) {
            if (!LoadIni(file, &ini, &error)) {
                out->warnings.push_back(WithoutFolder(error, file));
                continue;
            }
            for (const IniSection& section : ini.sections)
                if (section.Is("Solar") && EqualsNoCase(section.Str("type"), "DOCKING_RING"))
                    dockingRings_.emplace(ToLower(section.Str("nickname")), true);
        }
        arrivals_.assign(index.universe.jumps.size(), std::string());
    }

    void Read(size_t system)
    {
        IniFile ini;
        std::string error;
        const fs::path& file = index_.universe.systems[system].file;
        if (!LoadIni(file, &ini, &error)) {
            out_->systems[system].known = false;
            out_->warnings.push_back(file.empty() ? "the game's files name none for the system " + index_.universe.systems[system].nickname : WithoutFolder(error, file));
            return;
        }
        ReadStretches(ini, system);
        ReadPlaces(ini, system);
        lanes_.push_back({system, LanesOf(ini)});
        std::vector<Deadly> deadly;
        for (const IniSection& section : ini.sections) {
            Deadly zone;
            if (section.Is("Zone") && ReadDeadly(section, &zone))
                deadly.push_back(zone);
        }
        deadly_.push_back(std::move(deadly));
    }

    // Once every system is read: where a jump comes out is named in the file of the system it
    // leaves from, and is an object of the one it goes to.
    void Join()
    {
        const std::vector<Jump>& jumps = index_.universe.jumps;
        for (size_t i = 0; i < jumps.size(); ++i) {
            const auto object = objects_.find(Key(jumps[i].to, arrivals_[i]));
            if (!arrivals_[i].empty() && object != objects_.end())
                out_->arriveAt[i] = AddPlace(static_cast<size_t>(jumps[i].to), arrivals_[i], object->second);
            if (out_->arriveAt[i] < 0)
                out_->warnings.push_back("jump " + jumps[i].nickname + " comes out nowhere that is known; how watched that place is cannot be said");
        }
        for (size_t l = 0; l < lanes_.size(); ++l) {
            SystemPatrols& system = out_->systems[lanes_[l].first];
            for (Spot& place : system.places)
                place.stretches = StretchesNear(place.at, system.stretches);
            const size_t count = system.places.size();
            system.byLane.resize(count * count);
            system.straight.resize(count * count);
            for (size_t a = 0; a < count; ++a) {
                for (size_t b = 0; b < count; ++b) {
                    if (a == b)
                        continue;
                    const SpacePoint& from = system.places[a].at;
                    const SpacePoint& to = system.places[b].at;
                    system.straight[a * count + b] =
                        Measure({{from, to, Length(to - from), false}}, system.places[a], system.stretches, deadly_[l]);
                    system.byLane[a * count + b] = lanes_[l].second.empty() ? system.straight[a * count + b] :
                        Measure(FastestWay(from, to, lanes_[l].second), system.places[a], system.stretches, deadly_[l]);
                }
            }
        }
    }

private:
    static std::string Key(int system, std::string_view object) { return std::to_string(system) + "/" + ToLower(object); }

    int AddPlace(size_t system, std::string_view object, const SpacePoint& at)
    {
        std::vector<Spot>& places = out_->systems[system].places;
        for (size_t i = 0; i < places.size(); ++i)
            if (EqualsNoCase(places[i].object, object))
                return static_cast<int>(i);
        Spot place;
        place.object = std::string(object);
        place.at = at;
        places.push_back(std::move(place));
        return static_cast<int>(places.size()) - 1;
    }

    void ReadStretches(const IniFile& ini, size_t system)
    {
        std::unordered_map<std::string, Flies> patrols;
        for (const IniSection& section : ini.sections)
            if (section.Is("EncounterParameters") && !section.Str("filename").empty())
                patrols.emplace(ToLower(section.Str("nickname")), encounters_.How(section.Str("filename")));
        for (const IniSection& section : ini.sections) {
            const IniEntry* size = section.Find("size");
            if (!section.Is("Zone") || section.Str("path_label").empty() || size == nullptr || size->values.size() < 2 ||
                !EqualsNoCase(section.Str("shape"), "CYLINDER"))
                continue;
            const double density = section.Num("density"), seconds = section.Num("repop_time");
            PatrolStretch stretch;
            bool unread = false;
            stretch.flownBy = SharesOf(section, patrols, scanning_, &unread);
            if (unread && density > 0.0)
                out_->systems[system].known = false;
            if (stretch.flownBy.empty() || density <= 0.0)
                continue;
            stretch.path = ToLower(section.Str("path_label"));
            const SpacePoint middle = PointFrom(section, "pos");
            const SpacePoint half = TurnFrom(section).y * Times(size->Num(1), 0.5);  // a cylinder stands on its own y
            stretch.from = middle - half;
            stretch.to = middle + half;
            stretch.metresPerPatrol = kPatrolsApartMetres + kRollSeconds * std::max(1.0, seconds / density) * kCruiseMetresPerSecond;
            out_->systems[system].stretches.push_back(std::move(stretch));
        }
    }

    void ReadPlaces(const IniFile& ini, size_t system)
    {
        const std::vector<Jump>& jumps = index_.universe.jumps;
        std::unordered_map<std::string, const IniSection*> doors;  // where a base is docked with, by the base
        std::vector<std::string> order;
        for (const IniSection& section : ini.sections) {
            if (!section.Is("Object"))
                continue;
            const std::string_view name = section.Str("nickname");
            const SpacePoint at = PointFrom(section, "pos");
            objects_.emplace(Key(static_cast<int>(system), name), at);
            if (const IniEntry* destination = section.Find("goto"); destination != nullptr && !name.empty()) {
                for (size_t i = 0; i < jumps.size(); ++i) {
                    if (jumps[i].from != static_cast<int>(system) || out_->leaveAt[i] >= 0 || !EqualsNoCase(jumps[i].nickname, name))
                        continue;
                    out_->leaveAt[i] = AddPlace(system, name, at);
                    arrivals_[i] = std::string(destination->Str(1));
                    break;
                }
            }
            // The first object with the base stands for it, unless there is a docking ring.
            const bool ring = dockingRings_.count(ToLower(section.Str("archetype"))) != 0;
            const std::string base = ToLower(ring ? section.Str("dock_with") : section.Str("base"));
            if (base.empty())
                continue;
            const auto added = doors.emplace(base, &section);
            if (added.second)
                order.push_back(base);
            else if (ring && dockingRings_.count(ToLower(added.first->second->Str("archetype"))) == 0)
                added.first->second = &section;
        }
        for (const std::string& name : order) {
            const int base = index_.universe.FindBase(name);
            if (base < 0 || index_.universe.bases[static_cast<size_t>(base)].system != static_cast<int>(system))
                continue;
            const IniSection& door = *doors[name];
            out_->baseAt[static_cast<size_t>(base)] = AddPlace(system, door.Str("nickname"), PointFrom(door, "pos"));
        }
    }

    const Index& index_;
    PatrolMap* out_;
    Encounters encounters_;
    std::unordered_map<std::string, int> scanning_;      // factions that look for anything, by lower-cased nickname
    std::unordered_map<std::string, bool> dockingRings_; // archetypes that are one
    std::unordered_map<std::string, SpacePoint> objects_;     // every object, by system and lower-cased nickname
    std::vector<std::string> arrivals_;                  // per jump: the object it comes out at
    std::vector<std::pair<size_t, std::vector<Lane>>> lanes_;  // per system that could be read
    std::vector<std::vector<Deadly>> deadly_;            // the same systems
};

void ReadHabits(const Index& index, PatrolMap* out)
{
    out->habits.assign(index.factions.factions.size(), PatrolMap::Habit());
    IniFile ini;
    std::string error;
    const fs::path file = index.files.dataDir / "MISSIONS" / "faction_prop.ini";
    if (!LoadIni(file, &ini, &error)) {
        out->warnings.push_back(WithoutFolder(error, file));
        return;
    }
    std::vector<char> seen(out->habits.size(), 0);
    for (const IniSection& section : ini.sections) {
        if (!section.Is("FactionProps"))
            continue;
        const int faction = index.factions.Find(section.Str("affiliation"));
        if (faction < 0 || seen[static_cast<size_t>(faction)] != 0)
            continue;
        seen[static_cast<size_t>(faction)] = 1;
        PatrolMap::Habit& habit = out->habits[static_cast<size_t>(faction)];
        habit.scanChance = std::clamp(section.Num("scan_chance", habit.scanChance), 0.0, 1.0);
        const std::string_view announces = section.Str("scan_announce");
        if (!announces.empty())
            habit.announces = EqualsNoCase(announces, "true") || announces == "1";
    }
}

}  // namespace

// --- the rules --------------------------------------------------------------------------------------------

Meeting WhenMet(bool lawful, double standing)
{
    if (AttitudeAt(standing) == Attitude::Hostile)
        return Meeting::Attacks;
    return !lawful && standing > kRobbersSpareAbove ? Meeting::LeavesAlone : Meeting::Scans;
}

WatchLevel LevelAt(double chanceOfScan)
{
    if (chanceOfScan >= 0.5)
        return WatchLevel::HeavilyWatched;
    return chanceOfScan >= 0.2 ? WatchLevel::Watched : WatchLevel::Quiet;
}

void Watch::Add(const Watch& more)
{
    law += more.law;
    robbers += more.robbers;
    passed *= more.passed;
    notKnown += more.notKnown;
}

WatchLevel Watch::Level() const
{
    const WatchLevel level = LevelAt(ChanceOfScan());
    return notKnown > 0 && level != WatchLevel::HeavilyWatched ? WatchLevel::NotKnown : level;
}

double Watch::Odds() const
{
    double odds = passed;
    for (int i = 0; i < notKnown; ++i)
        odds *= kNotKnownPassed;
    return odds;
}

const Passage* SystemPatrols::Find(int from, int to, bool straightAcross) const
{
    const size_t count = places.size();
    if (from < 0 || to < 0 || static_cast<size_t>(from) >= count || static_cast<size_t>(to) >= count)
        return nullptr;
    const std::vector<Passage>& flights = straightAcross ? straight : byLane;
    const size_t i = static_cast<size_t>(from) * count + static_cast<size_t>(to);
    return i < flights.size() ? &flights[i] : nullptr;
}

void LoadPatrols(const Index& index, PatrolMap* out)
{
    const auto started = std::chrono::steady_clock::now();
    *out = PatrolMap();
    out->systems.resize(index.universe.systems.size());
    out->leaveAt.assign(index.universe.jumps.size(), -1);
    out->arriveAt.assign(index.universe.jumps.size(), -1);
    out->baseAt.assign(index.universe.bases.size(), -1);
    ReadHabits(index, out);
    Reader reader(index, out);
    for (size_t i = 0; i < out->systems.size(); ++i)
        reader.Read(i);
    reader.Join();
    out->buildMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// --- adding up ----------------------------------------------------------------------------------------------

namespace {

Watch NobodyKnows()
{
    Watch watch;
    watch.notKnown = 1;
    return watch;
}

}  // namespace

// Adds up the patrols of one flight. A spot has one patrol of the law and one of robbers at the
// most, whatever number of paths run there; which of the factions flies it is shared out between
// all that are near.
class Exposure::Sum {
public:
    Sum(const Exposure& exposure, const SystemPatrols* system, const std::vector<Weight>* weights, std::vector<Watcher>* watchers)
        : exposure_(exposure), system_(system), weights_(weights), watchers_(watchers) {}

    void In(const SystemPatrols* system, const std::vector<Weight>* weights)
    {
        system_ = system;
        weights_ = weights;
    }

    void Fly(const Passage& flight, bool first)
    {
        for (const Passage::Stop& stop : flight.stops)
            Meet(stop.stretches, -1.0, stop.laneEnd ? &Watcher::atLaneEnds : first ? &Watcher::whereItBegins : &Watcher::whereItTurns);
        for (const Passage::Open& open : flight.open)
            Meet(open.stretches, open.metres, &Watcher::inTheOpen);
    }

    // metres < 0: a spot where the ship turns up.
    void Meet(const std::vector<int>& near, double metres, bool Watcher::*where)
    {
        double most[2] = {0.0, 0.0}, all[2] = {0.0, 0.0}, logs[2] = {0.0, 0.0};
        for (const int s : near) {
            const Weight& weight = (*weights_)[static_cast<size_t>(s)];
            const double times = Times(s, metres);
            const double parts[2] = {weight.law * times, weight.robbers * times};
            for (int side = 0; side < 2; ++side) {
                most[side] = std::max(most[side], parts[side]);
                all[side] += parts[side];
            }
            logs[0] += weight.lawLog * times;
            logs[1] += weight.robbersLog * times;
        }
        watch_.law += most[0];
        watch_.robbers += most[1];
        const double shareOut[2] = {all[0] > 0.0 ? most[0] / all[0] : 0.0, all[1] > 0.0 ? most[1] / all[1] : 0.0};
        log_ += logs[0] * shareOut[0] + logs[1] * shareOut[1];
        if (watchers_ == nullptr)
            return;
        for (const int s : near) {
            for (const PatrolStretch::Share& share : system_->stretches[static_cast<size_t>(s)].flownBy) {
                const Interest& interest = exposure_.interests_[static_cast<size_t>(share.faction)];
                if (!interest.counts)
                    continue;
                Watcher& watcher = Of(share.faction, interest);
                watcher.patrols += fl::Times(fl::Times(Times(s, metres), share.part), shareOut[interest.lawful ? 0 : 1]);
                watcher.*where = true;
            }
        }
    }

    Watch Result()
    {
        watch_.passed = std::exp(log_);
        if (watchers_ != nullptr) {
            const std::vector<std::string>& names = exposure_.index_.factionNames;
            std::sort(watchers_->begin(), watchers_->end(), [&](const Watcher& a, const Watcher& b) {
                if (a.lawful != b.lawful) return a.lawful;
                if (a.patrols != b.patrols) return a.patrols > b.patrols;
                const std::string& nameA = names[static_cast<size_t>(a.faction)];
                const std::string& nameB = names[static_cast<size_t>(b.faction)];
                return nameA != nameB ? LessNoCase(nameA, nameB) : a.faction < b.faction;
            });
        }
        return watch_;
    }

private:
    double Times(int stretch, double metres) const
    {
        return metres < 0.0 ? 1.0 : metres / system_->stretches[static_cast<size_t>(stretch)].metresPerPatrol;
    }

    Watcher& Of(int faction, const Interest& interest)
    {
        for (Watcher& watcher : *watchers_)
            if (watcher.faction == faction)
                return watcher;
        Watcher watcher;
        watcher.faction = faction;
        watcher.lawful = interest.lawful;
        watcher.keenness = interest.keenness;
        watchers_->push_back(watcher);
        return watchers_->back();
    }

    const Exposure& exposure_;
    const SystemPatrols* system_;
    const std::vector<Weight>* weights_;
    std::vector<Watcher>* watchers_;
    Watch watch_;
    double log_ = 0.0;
};

Exposure::Exposure(const Index& index, const PatrolMap& map, int good, const Situation* pilot) : index_(index), map_(map), good_(good)
{
    const std::vector<Faction>& factions = index.factions.factions;
    interests_.resize(factions.size());
    if (good >= 0 && static_cast<size_t>(good) < index.goodScans.size()) {
        for (const Index::Scan& scan : index.goodScans[static_cast<size_t>(good)]) {
            const size_t f = static_cast<size_t>(scan.faction);
            Interest& interest = interests_[f];
            interest.lawful = factions[f].legality == Legality::Lawful;
            interest.keenness = scan.keenness;
            interest.counts = pilot == nullptr || WhenMet(interest.lawful, pilot->Standing(factions[f].nickname)) != Meeting::LeavesAlone;
            const double chance = f < map.habits.size() ? map.habits[f].scanChance : PatrolMap::Habit().scanChance;
            interest.log = std::log(1.0 - std::min(chance, 0.999));  // one that always scans, all but a hair
        }
    }
    weights_.resize(map.systems.size());
    for (size_t s = 0; s < map.systems.size(); ++s) {
        weights_[s].resize(map.systems[s].stretches.size());
        for (size_t i = 0; i < weights_[s].size(); ++i) {
            Weight& weight = weights_[s][i];
            for (const PatrolStretch::Share& share : map.systems[s].stretches[i].flownBy) {
                const Interest& interest = interests_[static_cast<size_t>(share.faction)];
                if (!interest.counts)
                    continue;
                (interest.lawful ? weight.law : weight.robbers) += share.part;
                (interest.lawful ? weight.lawLog : weight.robbersLog) += share.part * interest.log;
            }
        }
    }
}

Watch Exposure::Along(int system, const Passage& flight, std::vector<Watcher>* watchers) const
{
    if (watchers != nullptr)
        watchers->clear();
    if (system < 0 || static_cast<size_t>(system) >= weights_.size())
        return NobodyKnows();
    Sum sum(*this, &map_.systems[static_cast<size_t>(system)], &weights_[static_cast<size_t>(system)], watchers);
    sum.Fly(flight, true);
    Watch watch = sum.Result();
    watch.notKnown = map_.systems[static_cast<size_t>(system)].known ? 0 : 1;
    return watch;
}

Watch Exposure::Along(int system, const std::vector<const Passage*>& flights, std::vector<Watcher>* watchers) const
{
    if (watchers != nullptr)
        watchers->clear();
    if (system < 0 || static_cast<size_t>(system) >= weights_.size())
        return NobodyKnows();
    Sum sum(*this, &map_.systems[static_cast<size_t>(system)], &weights_[static_cast<size_t>(system)], watchers);
    for (size_t i = 0; i < flights.size(); ++i)
        sum.Fly(*flights[i], i == 0);
    Watch watch = sum.Result();
    watch.notKnown = map_.systems[static_cast<size_t>(system)].known ? 0 : 1;
    return watch;
}

Watch Exposure::Crossing(int system) const
{
    if (system < 0 || static_cast<size_t>(system) >= weights_.size())
        return NobodyKnows();
    const SystemPatrols& patrols = map_.systems[static_cast<size_t>(system)];
    const size_t count = patrols.places.size();
    Watch mean;
    mean.passed = 0.0;
    mean.notKnown = patrols.known ? 0 : 1;
    size_t flights = 0;
    for (size_t a = 0; a < count; ++a) {
        for (size_t b = 0; b < count; ++b) {
            if (a == b)
                continue;
            const Watch one = Along(system, patrols.byLane[a * count + b]);
            mean.law += one.law;
            mean.robbers += one.robbers;
            mean.passed += one.passed;
            ++flights;
        }
    }
    if (flights == 0)
        return patrols.known ? Watch() : NobodyKnows();
    mean.law /= static_cast<double>(flights);
    mean.robbers /= static_cast<double>(flights);
    mean.passed /= static_cast<double>(flights);
    return mean;
}

Watch Exposure::Through(int jump, std::vector<Watcher>* watchers) const
{
    if (watchers != nullptr)
        watchers->clear();
    if (jump < 0 || static_cast<size_t>(jump) >= map_.leaveAt.size() || static_cast<size_t>(jump) >= index_.universe.jumps.size())
        return NobodyKnows();
    const Jump& way = index_.universe.jumps[static_cast<size_t>(jump)];
    Sum sum(*this, nullptr, nullptr, watchers);
    int notKnown = 0;  // of its two ends
    const auto at = [&](int system, int place) {
        const bool there = system >= 0 && static_cast<size_t>(system) < weights_.size() && place >= 0;
        notKnown += !there || !map_.systems[static_cast<size_t>(system)].known;
        if (!there)
            return;
        const SystemPatrols& patrols = map_.systems[static_cast<size_t>(system)];
        sum.In(&patrols, &weights_[static_cast<size_t>(system)]);
        sum.Meet(patrols.places[static_cast<size_t>(place)].stretches, -1.0, &Watcher::whereItBegins);
    };
    at(way.from, map_.leaveAt[static_cast<size_t>(jump)]);
    at(way.to, map_.arriveAt[static_cast<size_t>(jump)]);
    Watch watch = sum.Result();
    watch.notKnown = notKnown;
    return watch;
}

bool Exposure::AnyoneLooks(int system) const
{
    if (system < 0 || static_cast<size_t>(system) >= weights_.size())
        return false;
    for (const Weight& weight : weights_[static_cast<size_t>(system)])
        if (weight.law > 0.0 || weight.robbers > 0.0)
            return true;
    return false;
}

}  // namespace fl
