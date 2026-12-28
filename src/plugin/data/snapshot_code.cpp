#include "snapshot_code.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tv::data {
namespace {

// The first byte. What fl::Snapshot learns later goes behind the rest under the next number, and
// Unpack goes on reading this one.
constexpr char kKind = 1;

#if defined(NDEBUG) && defined(_M_IX86)
// Whoever gives the snapshot another field gets here: it would be forgotten without a word. Add it to
// Pack and Unpack (see kKind), or give it a column (remembered.cpp), and put the new size here.
static_assert(sizeof(fl::Snapshot) == 616, "fl::Snapshot has changed: see what Pack and Unpack make of it");
#endif

constexpr int kDeepest = 8;  // texts inside texts; the reader of the saves goes no deeper than 5

// Whole numbers take as many bytes as they need, seven bits in each; what can be below zero has its
// sign in the lowest bit.
class Writer {
public:
    void Whole(uint64_t value)
    {
        for (; value >= 0x80; value >>= 7)
            bytes_ += static_cast<char>(value | 0x80);
        bytes_ += static_cast<char>(value);
    }
    void Signed(int64_t value) { Whole((static_cast<uint64_t>(value) << 1) ^ static_cast<uint64_t>(value >> 63)); }
    void Flag(bool value) { bytes_ += static_cast<char>(value); }

    // The saves have their numbers in decimals, with six behind the point at the most. As millionths those
    // are short. A number that is not exactly so many millionths is kept as it is, behind a 1.
    void Real(double value)
    {
        if (std::fabs(value) < 1e9) {
            const int64_t millionths = std::llround(value * 1e6);
            const double back = static_cast<double>(millionths) / 1e6;
            if (std::memcmp(&back, &value, sizeof(value)) == 0) {
                Whole(((static_cast<uint64_t>(millionths) << 1) ^ static_cast<uint64_t>(millionths >> 63)) << 1);
                return;
            }
        }
        Whole(1);
        char raw[sizeof(value)];
        std::memcpy(raw, &value, sizeof(value));
        bytes_.append(raw, sizeof(raw));
    }
    void Text(const std::string& text)
    {
        Whole(text.size());
        bytes_ += text;
    }
    void Raw(std::string_view bytes) { bytes_ += bytes; }

    template <class List, class One>
    void Each(const List& list, One one)
    {
        Whole(list.size());
        for (const auto& item : list)
            one(item);
    }
    // Ascending, each as how far it is from the one before.
    void Ids(const std::unordered_set<uint32_t>& ids)
    {
        std::vector<uint32_t> sorted(ids.begin(), ids.end());
        std::sort(sorted.begin(), sorted.end());
        uint32_t before = 0;
        Each(sorted, [&](uint32_t id) {
            Whole(id - before);
            before = id;
        });
    }
    void Tallies(const std::vector<fl::Snapshot::Tally>& tallies)
    {
        Each(tallies, [&](const fl::Snapshot::Tally& tally) {
            Whole(tally.what);
            Signed(tally.count);
        });
    }
    void Log(const fl::LogText& text)
    {
        Whole(text.id);
        Each(text.values, [&](const fl::LogText::Value& value) {
            bytes_ += value.kind;
            Whole(value.value);
        });
        Each(text.parts, [&](const fl::LogText& part) { Log(part); });
    }

    std::string Take() { return std::move(bytes_); }

private:
    std::string bytes_;
};

// The other way. The first thing that does not fit spoils it: all it gives after that is nothing.
class Reader {
public:
    explicit Reader(std::string_view bytes) : at_(bytes.data()), end_(bytes.data() + bytes.size()) {}

    bool ok() const { return ok_; }
    bool AtEnd() const { return ok_ && at_ == end_; }
    size_t Left() const { return static_cast<size_t>(end_ - at_); }

    uint64_t Whole()
    {
        uint64_t value = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (at_ == end_)
                break;
            const auto byte = static_cast<unsigned char>(*at_++);
            value |= static_cast<uint64_t>(byte & 0x7F) << shift;
            if (byte < 0x80)
                return ok_ ? value : 0;
        }
        return Spoil();
    }
    int64_t Signed()
    {
        const uint64_t value = Whole();
        return static_cast<int64_t>(value >> 1) ^ -static_cast<int64_t>(value & 1);
    }
    uint32_t Id()
    {
        const uint64_t value = Whole();
        return static_cast<uint32_t>(value <= UINT32_MAX ? value : Spoil());
    }
    int Int()
    {
        const int64_t value = Signed();
        return static_cast<int>(value >= INT32_MIN && value <= INT32_MAX ? value : static_cast<int64_t>(Spoil()));
    }
    char Byte()
    {
        const std::string_view one = Raw(1);
        return one.empty() ? '\0' : one[0];
    }
    bool Flag() { return Byte() != 0; }
    double Real()
    {
        const uint64_t value = Whole();
        if ((value & 1) == 0) {
            const uint64_t sign = value >> 1;
            return static_cast<double>(static_cast<int64_t>(sign >> 1) ^ -static_cast<int64_t>(sign & 1)) / 1e6;
        }
        double kept = 0.0;
        const std::string_view raw = Raw(sizeof(kept));
        if (!raw.empty())
            std::memcpy(&kept, raw.data(), sizeof(kept));
        return kept;
    }
    std::string_view Raw(uint64_t length)
    {
        if (!ok_ || length > Left()) {
            Spoil();
            return std::string_view();
        }
        const std::string_view bytes(at_, static_cast<size_t>(length));
        at_ += static_cast<size_t>(length);
        return bytes;
    }
    std::string Text() { return std::string(Raw(Whole())); }

    // Fills a list, whose items take `least` bytes each at the least: a length that cannot be is found out here,
    // and not by asking Windows for that much memory.
    template <class Item, class One>
    void Each(std::vector<Item>* list, size_t least, One one)
    {
        list->clear();
        const uint64_t count = Whole();
        if (count > Left() / least) {
            Spoil();
            return;
        }
        list->resize(static_cast<size_t>(count));
        for (Item& item : *list) {
            if (!ok_)
                return;
            one(&item);
        }
    }
    void Ids(std::unordered_set<uint32_t>* ids)
    {
        std::vector<uint32_t> sorted;
        uint32_t before = 0;
        Each(&sorted, 1, [&](uint32_t* id) { *id = before += Id(); });
        ids->clear();
        ids->reserve(sorted.size());
        ids->insert(sorted.begin(), sorted.end());
    }
    void Tallies(std::vector<fl::Snapshot::Tally>* tallies)
    {
        Each(tallies, 2, [&](fl::Snapshot::Tally* tally) {
            tally->what = Id();
            tally->count = Int();
        });
    }
    void Log(fl::LogText* text, int depth)
    {
        if (depth > kDeepest) {
            Spoil();
            return;
        }
        text->id = Id();
        Each(&text->values, 2, [&](fl::LogText::Value* value) {
            value->kind = Byte();
            value->value = Id();
        });
        Each(&text->parts, 3, [&](fl::LogText* part) { Log(part, depth + 1); });
    }

private:
    uint64_t Spoil()
    {
        ok_ = false;
        at_ = end_;
        return 0;
    }

    const char* at_;
    const char* end_;
    bool ok_ = true;
};

uint32_t Word(const char* at)
{
    uint32_t word = 0;
    std::memcpy(&word, at, sizeof(word));
    return word;
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// A snapshot as bytes. Pack and Unpack go through the same things in the same order.
// ------------------------------------------------------------------------------------------------

std::string Pack(const fl::Snapshot& save)
{
    Writer out;
    out.Raw(std::string_view(&kKind, 1));
    const fl::Pilot& pilot = save.pilot;
    out.Whole(pilot.ship);
    out.Signed(pilot.kills);
    out.Signed(pilot.missionsDone);
    out.Text(pilot.mission);
    out.Each(pilot.cargo, [&](const fl::Pilot::Cargo& cargo) {
        out.Whole(cargo.item);
        out.Signed(cargo.count);
    });
    out.Each(pilot.standing, [&](const fl::Pilot::Standing& standing) {
        out.Text(standing.faction);
        out.Real(standing.value);
    });
    out.Ids(pilot.lockedGates);

    out.Real(save.x);
    out.Real(save.y);
    out.Real(save.z);
    out.Whole(save.room);
    out.Text(save.affiliation);
    out.Each(save.fitted, [&](const fl::Snapshot::Fitted& fitted) {
        out.Whole(fitted.item);
        out.Text(fitted.hardpoint);
        out.Real(fitted.condition);
    });
    out.Each(save.hold, [&](const fl::Snapshot::Carried& load) {
        out.Whole(load.item);
        out.Signed(load.count);
        out.Real(load.condition);
        out.Flag(load.mission);
    });
    out.Each(save.parts, [&](const fl::Snapshot::Part& part) {
        out.Text(part.name);
        out.Real(part.condition);
    });
    out.Real(save.hull);

    out.Tallies(save.killsByShip);
    out.Tallies(save.missionsDone);
    out.Tallies(save.missionsFailed);
    out.Tallies(save.missionsGivenUp);
    out.Flag(save.storyMission);
    out.Real(save.worthGoal);
    out.Text(save.job.type);
    out.Whole(save.job.offeredBy);
    out.Whole(save.job.against);
    out.Whole(save.job.offeredAt);
    out.Whole(save.job.system);
    out.Real(save.job.reward);
    out.Real(save.job.difficulty);
    out.Each(save.log, [&](const fl::LogText& line) { out.Log(line); });

    out.Ids(save.visited.systems);
    out.Ids(save.visited.bases);
    out.Ids(save.visited.holes);
    uint32_t before = 0;
    out.Each(save.map, [&](const fl::Snapshot::Mark& mark) {  // ascending
        out.Whole(mark.what - before);
        out.Signed(mark.flags);
        before = mark.what;
    });
    return out.Take();
}

bool Unpack(std::string_view bytes, fl::Snapshot* save)
{
    Reader in(bytes);
    if (in.Byte() != kKind)
        return false;
    fl::Pilot& pilot = save->pilot;
    pilot.ship = in.Id();
    pilot.kills = in.Int();
    pilot.missionsDone = in.Int();
    pilot.mission = in.Text();
    in.Each(&pilot.cargo, 2, [&](fl::Pilot::Cargo* cargo) {
        cargo->item = in.Id();
        cargo->count = in.Int();
    });
    in.Each(&pilot.standing, 2, [&](fl::Pilot::Standing* standing) {
        standing->faction = in.Text();
        standing->value = in.Real();
    });
    in.Ids(&pilot.lockedGates);

    save->x = in.Real();
    save->y = in.Real();
    save->z = in.Real();
    save->room = in.Id();
    save->affiliation = in.Text();
    in.Each(&save->fitted, 3, [&](fl::Snapshot::Fitted* fitted) {
        fitted->item = in.Id();
        fitted->hardpoint = in.Text();
        fitted->condition = in.Real();
    });
    in.Each(&save->hold, 4, [&](fl::Snapshot::Carried* load) {
        load->item = in.Id();
        load->count = in.Int();
        load->condition = in.Real();
        load->mission = in.Flag();
    });
    in.Each(&save->parts, 2, [&](fl::Snapshot::Part* part) {
        part->name = in.Text();
        part->condition = in.Real();
    });
    save->hull = in.Real();

    in.Tallies(&save->killsByShip);
    in.Tallies(&save->missionsDone);
    in.Tallies(&save->missionsFailed);
    in.Tallies(&save->missionsGivenUp);
    save->storyMission = in.Flag();
    save->worthGoal = in.Real();
    save->job.type = in.Text();
    save->job.offeredBy = in.Id();
    save->job.against = in.Id();
    save->job.offeredAt = in.Id();
    save->job.system = in.Id();
    save->job.reward = in.Real();
    save->job.difficulty = in.Real();
    in.Each(&save->log, 3, [&](fl::LogText* line) { in.Log(line, 0); });

    in.Ids(&save->visited.systems);
    in.Ids(&save->visited.bases);
    in.Ids(&save->visited.holes);
    uint32_t before = 0;
    in.Each(&save->map, 2, [&](fl::Snapshot::Mark* mark) {
        mark->what = before += in.Id();
        mark->flags = in.Int();
    });
    return in.AtEnd();
}

// ------------------------------------------------------------------------------------------------
// The difference between two of them: again and again some new bytes, and then a piece of `from`.
//   how many new bytes, those bytes, how long the piece is, where in `from` it begins (counted from
//   the end of the piece before; left out if the piece has no length, which only the last can have)
// ------------------------------------------------------------------------------------------------

namespace {
constexpr int kSlotBits = 14;
constexpr size_t kNowhere = SIZE_MAX;
size_t SlotOf(const char* at) { return (Word(at) * 2654435761u) >> (32 - kSlotBits); }
}  // namespace

std::string Difference(std::string_view from, std::string_view to)
{
    // Where in `from` four bytes were seen last.
    std::vector<size_t> seen(size_t(1) << kSlotBits, kNowhere);
    for (size_t i = 0; i + 4 <= from.size(); ++i)
        seen[SlotOf(from.data() + i)] = i;

    Writer out;
    size_t follow = 0;  // the end of the last piece
    size_t fresh = 0;   // the start of the bytes that are in no piece so far
    for (size_t at = 0; at < to.size();) {
        size_t best = 0, length = 0;
        const auto look = [&](size_t place, size_t least) {
            if (place == kNowhere || place >= from.size())
                return;
            const size_t most = std::min(from.size() - place, to.size() - at);
            size_t same = 0;
            while (same < most && from[place + same] == to[at + same])
                ++same;
            if (same >= least && same > length) {
                best = place;
                length = same;
            }
        };
        look(follow + (at - fresh), 4);  // as many bytes on: those between have changed
        look(follow, 4);                 // where the last piece ended: those between are new
        if (at + 4 <= to.size())
            look(seen[SlotOf(to.data() + at)], 7);  // anywhere; a jump has to be worth its own bytes
        if (length == 0) {
            ++at;
            continue;
        }
        out.Whole(at - fresh);
        out.Raw(to.substr(fresh, at - fresh));
        out.Whole(length);
        out.Signed(static_cast<int64_t>(best) - static_cast<int64_t>(follow));
        at += length;
        fresh = at;
        follow = best + length;
    }
    out.Whole(to.size() - fresh);
    out.Raw(to.substr(fresh));
    out.Whole(0);
    return out.Take();
}

bool Rebuild(std::string_view from, std::string_view difference, std::string* to)
{
    to->clear();
    Reader in(difference);
    constexpr uint64_t kMost = 16 * 1024 * 1024;  // no save comes near it
    size_t follow = 0;
    for (;;) {
        const std::string_view fresh = in.Raw(in.Whole());
        to->append(fresh);
        const uint64_t length = in.Whole();
        if (!in.ok())
            return false;
        if (length == 0)
            return in.AtEnd();
        const int64_t start = static_cast<int64_t>(follow) + in.Signed();
        if (!in.ok() || start < 0 || static_cast<uint64_t>(start) > from.size() || length > from.size() - static_cast<uint64_t>(start) ||
            to->size() + length > kMost)
            return false;
        to->append(from.substr(static_cast<size_t>(start), static_cast<size_t>(length)));
        follow = static_cast<size_t>(start) + static_cast<size_t>(length);
    }
}

uint32_t Checksum(std::string_view bytes)
{
    // Every step can be undone, so two that differ in one place stay different to the end.
    uint32_t sum = 2166136261u ^ static_cast<uint32_t>(bytes.size());
    const auto take = [&sum](uint32_t word) {
        sum = (sum ^ word) * 2654435761u;
        sum ^= sum >> 15;
    };
    size_t at = 0;
    for (; at + 4 <= bytes.size(); at += 4)
        take(Word(bytes.data() + at));
    for (; at < bytes.size(); ++at)
        take(static_cast<unsigned char>(bytes[at]));
    return sum;
}

}  // namespace tv::data
