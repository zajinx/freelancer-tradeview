#include "economy_writer.h"

#include "game_api.h"

#include <cstdarg>
#include <cstdio>

namespace tv::live {
namespace {

const unsigned int kPilot = 1;      // see watch.cpp
const float kDearest = 1000000.0f;  // see MultiplierFor
const float kMostTimes = 20.0f;     // a price asked for may be this many times the game's own, or that part of it
const int kGoodsTold = 12;          // in the log, of the base the pilot docks at

std::string Text(const char* format, ...)
{
    char text[512];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, _TRUNCATE, format, args);
    va_end(args);
    return text;
}

}  // namespace

EconomyWriter::EconomyWriter(const Outside& outside, PriceBook* book)
    : outside_(outside), own_(book == nullptr ? std::make_unique<PriceBook>() : nullptr), book_(book != nullptr ? book : own_.get()), back_(book_, outside.line)
{
}

int EconomyWriter::PriceInForce(uint32_t base, uint32_t good) const { return book_->InForce(base, good); }

std::string EconomyWriter::Name(uint32_t id) const
{
    const std::string name = outside_.nameOf(id);
    return name.empty() ? Text("%u", id) : name;
}

// ---------------------------------------------------------------------------------------------
// What gets into the log
// ---------------------------------------------------------------------------------------------

// The first failure. Nothing is set from here on; what was changed is put back in the next steps.
void EconomyWriter::Fail(const std::string& why)
{
    if (failed_)
        return;
    failed_ = true;
    const int changed = book_->ours - status_.stuck;
    outside_.line(("economy: switched off for this session: " + why +
                   (changed > 0 ? Text("; %d changed price%s to put back", changed, changed == 1 ? "" : "s") : std::string())).c_str());
    off_ = changed == 0;
    status_.state = EconomyStatus::State::Off;
    status_.waitsFor = EconomyStatus::For::Nothing;
    status_.later = 0;
    status_.why = why;
}

bool EconomyWriter::FailIn(const CallFault& fault)
{
    if (fault.function == nullptr)
        return false;
    char place[MAX_PATH + 32];
    Fail(Text("fault 0x%08lX at %s in %s", fault.fault.code, outside_.place(fault.fault.address, place, sizeof(place)), fault.function));
    return true;
}

void EconomyWriter::Wait(EconomyStatus::For what, const std::string& why)
{
    status_.state = EconomyStatus::State::Waiting;
    status_.waitsFor = what;
    status_.leftAlone = status_.later = 0;
    status_.why = why;
    if (waiting_ == why)
        return;
    waiting_ = why;
    outside_.line(("economy: no prices to set: " + why).c_str());
}

// What the trader asks there: he has copied it, or is about to, and nothing is changed there until the pilot has left.
void EconomyWriter::TellDocked(uint32_t base)
{
    const std::string where = Name(base);
    int told = 0;
    for (const BookedPrice& one : book_->places) {
        if (!one.ours || one.base != base)
            continue;
        if (++told <= kGoodsTold)
            outside_.line(Text("economy: at %s the trader asks %d for %s (%.0f in the game's files)", where.c_str(), one.now, Name(one.good).c_str(), one.before.price).c_str());
    }
    if (told == 0)
        outside_.line(("economy: at " + where + " every price is the game's own").c_str());
    else if (told > kGoodsTold)
        outside_.line(Text("economy: and %d more there", told - kGoodsTold).c_str());
}

// ---------------------------------------------------------------------------------------------
// One price
// ---------------------------------------------------------------------------------------------

template <class Call>
bool EconomyWriter::Ask(const char* function, const Call& call)
{
    CallFault fault;
    if (Guarded(call, &fault.fault))
        return true;
    fault.function = function;
    FailIn(fault);
    return false;
}

EconomyWriter::Result EconomyWriter::LeaveAlone(uint32_t base, uint32_t good, const char* why)
{
    if (firstLeft_.empty())
        firstLeft_ = Name(good) + " at " + Name(base) + ": " + why;
    return Result::LeftAlone;
}

// `mayChange` is false for the base the pilot is docked at: then a price that would have to be changed is Later.
EconomyWriter::Result EconomyWriter::SetOne(const EconomyApi& api, uint32_t base, uint32_t good, int price, bool mayChange)
{
    BookedPrice* known = book_->Find(base, good);
    if (known != nullptr && !known->ours)
        known = nullptr;
    BaseData* data = nullptr;
    MarketGoodInfo present = {};
    bool found = false;
    CallFault fault;
    if (!FindRecord(api, base, good, &data, &present, &found, &fault)) {
        FailIn(fault);
        return Result::Failed;
    }
    if (!found)
        return LeaveAlone(base, good, data == nullptr ? "the game has no such base" : "the base does not trade it");

    // Is the table what this plugin takes it for? The game's own functions read two of its values. They answer 0 when they have; with
    // another number they have not looked at any table, and that says nothing of how one is laid out.
    float said = 0.0f, ownPrice = 0.0f;
    int leastStock = 0, priceResult = 0, stockResult = 0, ownResult = 0;
    if (!Ask("pub::Market::GetPrice", [&] { priceResult = api.getPrice(base, good, said); }) ||
        !Ask("pub::Market::GetMinInventory", [&] { stockResult = api.getMinInventory(base, good, leastStock); }))
        return Result::Failed;
    if (present.good != good || (priceResult == 0 && said != present.price) || (stockResult == 0 && leastStock != present.leastStock)) {
        Fail(Text("the table of %s reads otherwise than the game says (%s: price %g and %g, stock %d and %d)", Name(base).c_str(),
                  Name(good).c_str(), present.price, said, present.leastStock, leastStock));
        return Result::Failed;
    }
    if (priceResult != 0 || stockResult != 0)
        return LeaveAlone(base, good, "the game's server does not answer for the base");
    // The same reading as fl::HasForSale: the kind of the line or its stock, either is enough. One of ours that is there all the same is put
    // back once the list is through.
    if (!list_->alsoWhereForSale && (present.type != kBaseOnlyBuys || present.leastStock > 0 || present.stock > 0))
        return LeaveAlone(base, good, "the base has it for sale");

    if (known != nullptr && present.price != static_cast<float>(known->now)) {
        const bool atRest = present.price == known->before.price;
        book_->Mark(known, false);
        known = nullptr;
        if (!atRest)
            return LeaveAlone(base, good, "something else changed its price");
    }
    const float before = known != nullptr ? known->before.price : present.price;
    if (!(before >= 1.0f && before <= kDearest) || before != static_cast<float>(static_cast<int>(before)))
        return LeaveAlone(base, good, "its price is not one that can be set");
    // The economy moves a price by half or so. Far more than that is a mistake, not a market.
    if (price < 1 || static_cast<float>(price) > before * kMostTimes || static_cast<float>(price) * kMostTimes < before)
        return LeaveAlone(base, good, "the price asked for is nowhere near the game's own");
    const float target = static_cast<float>(price);
    if (known != nullptr)
        known->pass = pass_;
    if (target == present.price)
        return Result::Right;
    if (!mayChange)
        return Result::Later;
    if (target == before)
        return PutOneBack(api, known);

    if (!Ask("pub::Market::GetNominalPrice", [&] { ownResult = api.getNominalPrice(good, ownPrice); }))
        return Result::Failed;
    float there = 0.0f, back = 0.0f;
    if (ownResult != 0 || !MultiplierFor(target, ownPrice, &there) || !MultiplierFor(before, ownPrice, &back))
        return LeaveAlone(base, good, "its price is not one that can be set");

    // First into the book, then into the game: what is not in the book would not find its way back.
    if (known == nullptr) {
        known = book_->Take(base, good);
        if (known == nullptr)
            return LeaveAlone(base, good, "there are more prices than can be remembered for putting them back");
        known->before = present;
        known->ownPrice = ownPrice;
        known->pass = pass_;
        known->stuck = false;
    }
    known->doubtful = true;  // until it has been read back
    known->now = price;
    book_->Mark(known, true);
    MarketGoodInfo wanted = present;
    wanted.price = target;
    const Written written = WriteRecord(api, data, base, wanted, ownPrice, &fault);
    const auto which = [&] { return Name(good) + " at " + Name(base); };
    switch (written.how) {
    case Written::How::Right: break;
    case Written::How::Fault: FailIn(fault); return Result::Failed;
    case Written::How::NoSuchPrice: Fail(which() + Text(" cannot be set to %d", price)); return Result::Failed;
    case Written::How::Gone: Fail(which() + " is gone after its price was set"); return Result::Failed;
    case Written::How::OtherPrice: Fail(which() + Text(" was set to %d, and %g is there", price, written.there)); return Result::Failed;
    case Written::How::MoreThanThePrice: Fail("setting the price of " + which() + " changed more than its price"); return Result::Failed;
    }
    if (!Ask("pub::Market::GetPrice", [&] { priceResult = api.getPrice(base, good, said); }))
        return Result::Failed;
    if (priceResult != 0 || said != target) {
        Fail(which() + Text(" was set to %d, and the game says %g", price, said));
        return Result::Failed;
    }
    known->doubtful = false;
    return Result::Set;
}

EconomyWriter::Result EconomyWriter::PutOneBack(const EconomyApi& api, BookedPrice* price)
{
    CallFault fault;
    switch (PutBack(api, book_, price, &fault)) {
    case CameBack::Yes: return Result::PutBack;
    case CameBack::NotOurs: return LeaveAlone(price->base, price->good, "something else changed its price");
    case CameBack::No: break;
    }
    if (!FailIn(fault))
        Fail(Name(price->good) + " at " + Name(price->base) + " could not be put back");
    return Result::Failed;
}

// ---------------------------------------------------------------------------------------------
// The steps
// ---------------------------------------------------------------------------------------------

void EconomyWriter::GoBack()
{
    const BackStep step = back_.Step(kPricesPerStep, kMillisecondsPerStep);
    status_.changed = step.waiting;
    status_.stuck = step.stuck;
    if (step.stuck > 0 && !FailIn(step.fault))
        Fail("a price could not be put back");  // says nothing if it has been said why
    off_ = failed_ && step.waiting == 0;
}

// Nobody is in a game the economy has to do with, and nothing of ours is in it any more. With the next pilot everything begins anew.
void EconomyWriter::Gone(uint64_t now)
{
    if (pilotThere_)
        goneSince_ = now;
    pilotThere_ = saved_ = false;
    first_ = 0;
    list_ = nullptr;
    begun_ = finished_ = false;
    later_ = 0;
    dockedAt_ = 0;
}

// Whether that is the list of a save the game being played has made itself: another one than was there when the pilot came, and too late to be
// that of a save the game before has made as it was left.
bool EconomyWriter::OfThisGame(const EconomyPrices& prices, uint64_t now)
{
    if (saved_ || prices.version == 0)
        return true;
    const bool another = first_ != 0 && prices.version != first_;
    saved_ = another && now - goneSince_ >= kSaveToListMs;
    first_ = prices.version;
    return saved_;
}

void EconomyWriter::Begin(const std::shared_ptr<const EconomyPrices>& prices)
{
    list_ = prices;
    status_.version = prices != nullptr ? prices->version : 0;
    ++pass_;
    begun_ = true;
    finished_ = false;
    next_ = 0;
    letGo_ = 0;
    set_ = putBack_ = right_ = leftAlone_ = later_ = steps_ = 0;
    laterAt_ = 0;
    laterAtMore_ = false;
    slowestMs_ = 0.0;
    firstLeft_.clear();
}

void EconomyWriter::Finish()
{
    finished_ = true;
    waiting_.clear();
    std::string text = Text("economy: %d price%s set and read back, %d put back, %d as they should be already", set_, set_ == 1 ? "" : "s", putBack_, right_);
    if (leftAlone_ > 0)
        text += Text(", %d left alone (the first is %s)", leftAlone_, firstLeft_.c_str());
    if (later_ > 0)
        text += Text(", %d to be set when the pilot has left %s", later_, Name(laterAt_).c_str());
    outside_.line((text + Text("; %d frame%s, the slowest %.2f ms", steps_, steps_ == 1 ? "" : "s", slowestMs_)).c_str());
}

void EconomyWriter::Work(const EconomyApi& api, uint32_t pilotAt)
{
    const double started = Milliseconds();
    ++steps_;
    for (int i = 0; i < kPricesPerStep && !finished_ && Milliseconds() - started < kMillisecondsPerStep; ++i) {
        Result result = Result::Right;
        uint32_t base = 0;
        if (list_ != nullptr && next_ < list_->prices.size()) {
            const EconomyPrice& price = list_->prices[next_++];
            base = price.base;
            result = SetOne(api, base, price.good, price.price, base != pilotAt);
        } else {
            while (letGo_ < PriceBook::kPlaces && !(book_->places[letGo_].ours && book_->places[letGo_].pass != pass_))
                ++letGo_;
            if (letGo_ == PriceBook::kPlaces) {
                finished_ = true;
                break;
            }
            BookedPrice& price = book_->places[letGo_++];
            base = price.base;
            result = base == pilotAt ? Result::Later : PutOneBack(api, &price);
        }
        if (result == Result::Failed)
            return;
        if (result == Result::Later) {
            laterAtMore_ = laterAtMore_ || (later_ > 0 && base != laterAt_);
            laterAt_ = base;
        }
        set_ += result == Result::Set;
        putBack_ += result == Result::PutBack;
        right_ += result == Result::Right;
        leftAlone_ += result == Result::LeftAlone;
        later_ += result == Result::Later;
    }
    const double took = Milliseconds() - started;
    if (took > slowestMs_)
        slowestMs_ = took;
    if (finished_)
        Finish();
}

void EconomyWriter::Step(const std::shared_ptr<const EconomyPrices>& prices, uint64_t now)
{
    if (failed_) {
        GoBack();  // costs nothing once there is nothing of ours in the game
        return;
    }
    // While something of ours is in the game, every frame asks whether it is a single-player one still, and whether its pilot is.
    if (now < nextLook_ && book_->ours == 0)
        return;
    nextLook_ = now + kBetweenLooksMs;
    if (prices == nullptr && book_->ours == 0) {
        Gone(now);  // as nobody looks at the game meanwhile, it may be another one by the time there is a list again
        waiting_.clear();
        status_ = EconomyStatus();
        status_.why = "there is no list of prices";
        return;
    }

    // Looked up afresh every time, as the probe does: server.dll comes and goes with the games played.
    const HMODULE common = GetModuleHandleW(L"common.dll"), server = GetModuleHandleW(L"server.dll");
    if (common == nullptr) {
        book_->Clear();  // they went with it
        status_.changed = 0;
        Gone(now);
        Wait(EconomyStatus::For::Other, "common.dll is not loaded");
        return;
    }
    EconomyApi api;
    if (const char* const missing = FindEconomyFunctions(common, server, &api)) {
        Fail(std::string("the game does not export ") + missing);
        return;
    }

    // Two questions, and both have to be answered with yes. In a multiplayer game no server runs in this
    // program, so the second fails whatever the first says.
    bool singlePlayer = false;
    unsigned int system = 0, base = 0;
    int result = -1;
    if (!Ask("SinglePlayer", [&] { singlePlayer = api.singlePlayer(); }))
        return;
    if (singlePlayer && server != nullptr && !Ask("pub::Player::GetSystem", [&] { result = api.getSystem(kPilot, system); }))
        return;
    if (!singlePlayer || result != 0 || system == 0) {
        if (book_->ours > 0)
            GoBack();  // everything, in this frame
        if (failed_)
            return;
        Gone(now);
        if (singlePlayer)
            Wait(EconomyStatus::For::Pilot, "no pilot is in the game");
        else
            Wait(EconomyStatus::For::SinglePlayer, "this is not a single-player game");
        return;
    }

    if (!Ask("pub::Player::GetBase", [&] { result = api.getBase(kPilot, base); }))
        return;
    if (result != 0) {
        Wait(EconomyStatus::For::Other, Text("GetBase gave %d", result));
        return;
    }
    pilotThere_ = true;
    book_->pilotAt = base;
    if (base != dockedAt_ && base != 0)
        TellDocked(base);
    dockedAt_ = base;
    if (prices != nullptr && !OfThisGame(*prices, now)) {
        Wait(EconomyStatus::For::OwnSave, "no save of the game that was loaded has counted yet");
        return;
    }
    waiting_.clear();

    const bool left = finished_ && later_ > 0 && (base != laterAt_ || laterAtMore_);  // the one that had to wait
    if (!begun_ || prices != list_ || left)
        Begin(prices);
    if (!finished_)
        Work(api, base);
    status_.changed = book_->ours;
    status_.leftAlone = leftAlone_;
    if (failed_)
        return;
    status_.later = later_;
    status_.waitsFor = EconomyStatus::For::Nothing;
    status_.why.clear();
    if (list_ == nullptr) {
        status_.state = EconomyStatus::State::Waiting;
        status_.waitsFor = EconomyStatus::For::Prices;
        status_.why = "there is no list of prices any more";
    } else if (!finished_) {
        status_.state = EconomyStatus::State::Working;
    } else if (later_ > 0) {
        status_.state = EconomyStatus::State::Waiting;
        status_.waitsFor = EconomyStatus::For::TakeOff;
        status_.why = "the pilot is docked, and the trader there keeps his prices";
    } else {
        status_.state = EconomyStatus::State::Done;
    }
    if (!finished_)
        nextLook_ = 0;
}

}  // namespace tv::live
