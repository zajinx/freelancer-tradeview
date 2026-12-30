#include "told.h"

#include <algorithm>
#include <cstdio>
#include <unordered_set>
#include <vector>

namespace {

// Text put together from numbers and words. A number is told so that no other one reads the same.
class Teller {
public:
    Teller& operator<<(const std::string& text) { return Word("'" + text + "'"); }
    Teller& operator<<(const char* label) { return Word(label); }
    Teller& operator<<(double value)
    {
        char text[40];
        std::snprintf(text, sizeof(text), "%.17g", value);
        return Word(text);
    }
    template <class Whole>
    Teller& operator<<(Whole value)
    {
        return Word(std::to_string(static_cast<long long>(value)));
    }
    Teller& operator<<(const std::unordered_set<uint32_t>& ids)
    {
        std::vector<uint32_t> sorted(ids.begin(), ids.end());
        std::sort(sorted.begin(), sorted.end());
        Word("{");
        for (const uint32_t id : sorted)
            *this << id;
        return Word("}");
    }
    Teller& operator<<(const std::vector<fl::Snapshot::Tally>& tallies)
    {
        Word("{");
        for (const fl::Snapshot::Tally& tally : tallies)
            *this << tally.what << tally.count;
        return Word("}");
    }
    Teller& operator<<(const fl::LogText& text)
    {
        *this << text.id << "(";
        for (const fl::LogText::Value& value : text.values)
            *this << value.kind << value.value;
        for (const fl::LogText& part : text.parts)
            *this << part;
        return Word(")");
    }
    Teller& operator<<(const fl::Place& place) { return *this << place.system << place.base << place.systemName << place.baseName; }
    Teller& operator<<(const fl::Thing& thing) { return *this << thing.index << thing.id << thing.nickname << thing.name; }
    void Line() { text_ += '\n'; }
    std::string text_;

private:
    Teller& Word(const std::string& word)
    {
        text_ += word;
        text_ += ' ';
        return *this;
    }
};

void Tell(Teller* t, const fl::Flight& flight)
{
    *t << "flight" << flight.state << flight.first << flight.last << flight.from << flight.to << flight.seconds << flight.began << flight.ended
       << flight.credits << flight.boughtToGoOn << flight.onwardIsKnown << flight.onwardTradedIn << flight.jumps << flight.destroyed << flight.missions << "stops";
    for (const fl::Place& stop : flight.stops)
        *t << stop;
    *t << "cargo";
    for (const fl::Flight::Load& load : flight.cargo)
        *t << load.good << load.count;
    t->Line();
    for (const fl::Event& event : flight.events) {
        *t << "  event" << event.kind << event.when << event.exact << event.credits << event.money << event.otherPlace << event.place << event.what << event.old
           << event.against << event.ware << event.count << event.traded << event.unitPrice << event.amount << event.before << event.after
           << event.number << event.numberBefore << event.crossing << event.withShip << event.story << event.forMission << event.supported << event.textId
           << event.text << "way";
        for (const fl::Hop& hop : event.way)
            *t << hop.jump << hop.from << hop.to << hop.kind << hop.name << hop.fromName << hop.toName << hop.fresh;
        t->Line();
    }
}

}  // namespace

std::string Told(const fl::Snapshot& save)
{
    Teller t;
    const fl::Pilot& p = save.pilot;
    t << "save" << save.file << save.content << save.savedAt << save.gameSeconds << p.name << p.system << p.base << p.money << p.rank << p.title
      << p.description << p.missionNum << p.secondsPlayed;
    t.Line();
    t << "pilot" << p.ship << p.lockedGates << p.kills << p.missionsDone << p.mission << "cargo";
    for (const fl::Pilot::Cargo& cargo : p.cargo)
        t << cargo.item << cargo.count;
    t.Line();
    for (const fl::Pilot::Standing& standing : p.standing) {
        t << "standing" << standing.faction << standing.value;
        t.Line();
    }
    t << "visited" << save.visited.systems << save.visited.bases << save.visited.holes;
    t.Line();
    for (const fl::Snapshot::Fitted& fitted : save.fitted) {
        t << "fitted" << fitted.item << fitted.hardpoint << fitted.condition;
        t.Line();
    }
    for (const fl::Snapshot::Carried& load : save.hold) {
        t << "hold" << load.item << load.count << load.condition << load.mission;
        t.Line();
    }
    for (const fl::Snapshot::Part& part : save.parts) {
        t << "part" << part.name << part.condition;
        t.Line();
    }
    t << "hull" << save.hull << "kills" << save.killsByShip << "missions" << save.missionsDone << save.missionsFailed << save.missionsGivenUp
      << save.storyMission << save.worthGoal;
    t.Line();
    t << "job" << save.job.type << save.job.offeredBy << save.job.against << save.job.offeredAt << save.job.system << save.job.reward << save.job.difficulty;
    t.Line();
    for (const fl::LogText& line : save.log) {
        t << "log" << line;
        t.Line();
    }
    for (const fl::Snapshot::Mark& mark : save.map) {
        t << "mark" << mark.what << mark.flags;
        t.Line();
    }
    t << "where" << save.x << save.y << save.z << save.room << save.affiliation;
    t.Line();
    return t.text_;
}

std::string Told(const tv::data::History& history)
{
    Teller t;
    t << "history" << history.careers << history.pilot << history.career << history.flightsOffLine << "line";
    for (const int save : history.line)
        t << save;
    t.Line();
    for (const tv::data::History::Moment& moment : history.moments) {
        t << "moment" << moment.file << moment.title << moment.savedAt << moment.written << moment.secondsPlayed << moment.credits << moment.level
          << moment.place << moment.career << moment.onLine << moment.shipName << moment.kills << moment.missionsDone;
        t.Line();
    }
    for (const fl::Flight& flight : history.flights)
        Tell(&t, flight);
    for (const std::vector<double>& faction : history.standing) {
        t << "standing";
        for (const double value : faction)
            t << value;
        t.Line();
    }
    for (const tv::data::History::OffLine& off : history.offLine) {
        t << "off the line" << off.from << "saves";
        for (const int save : off.moments)
            t << save;
        t.Line();
        for (const fl::Flight& flight : off.flights)
            Tell(&t, flight);
    }
    const fl::Ledger& ledger = history.ledger;
    t << "ledger" << ledger.seconds << ledger.first << ledger.last << ledger.goodsSpent << ledger.goodsEarned << ledger.ships << ledger.equipment
      << ledger.supplies << ledger.missions << ledger.otherIncome << ledger.otherCosts;
    t.Line();
    t << "past" << history.past.seed << history.past.now << "trades";
    for (const fl::MarketTrade& trade : history.past.trades)
        t << trade.at << trade.base << trade.good << trade.units;
    t.Line();
    for (const fl::Ledger::Run& run : ledger.runs) {
        t << "run" << run.good << run.origin << run.from << run.to << run.units << run.spent << run.earned << run.trips << run.seconds << run.addsUp;
        t.Line();
    }
    for (const fl::Ledger::GoodRecord& good : ledger.goods) {
        t << "good" << good.good << good.bought << good.pickedUp << good.sold << good.lost << good.held << good.spent << good.earned << good.heldCost;
        t.Line();
    }
    return t.text_;
}

std::string FirstDifference(const std::string& a, const std::string& b)
{
    const size_t length = std::min(a.size(), b.size());
    size_t at = 0;
    while (at < length && a[at] == b[at])
        ++at;
    if (at == length && a.size() == b.size())
        return std::string();
    const auto line = [at](const std::string& text) {
        const size_t start = at == 0 ? 0 : text.rfind('\n', at - 1) + 1;  // npos + 1 is 0
        return text.substr(start, std::min<size_t>(text.find('\n', at) - start, 700));
    };
    return "\n      " + line(a) + "\n      " + line(b);
}
