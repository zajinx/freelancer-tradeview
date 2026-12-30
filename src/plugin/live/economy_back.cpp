#include "economy_back.h"

#include <cstdio>
#include <cstring>

namespace tv::live {
namespace {

const unsigned int kPilot = 1;      // see watch.cpp
const float kDearest = 1000000.0f;  // in single precision a price above this can no longer be hit to the credit

bool Same(const MarketGoodInfo& a, const MarketGoodInfo& b)
{
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

template <class Call>
bool Try(const char* function, CallFault* fault, const Call& call)
{
    Fault what;
    if (Guarded(call, &what))
        return true;
    if (fault->function == nullptr)
        *fault = {function, what};
    return false;
}

// Whether a pilot is in the game, and where: into the book. Asked of a single-player game only.
bool PilotThere(const EconomyApi& api, PriceBook* book, CallFault* fault)
{
    unsigned int system = 0, base = 0;
    int known = -1;
    if (api.getSystem == nullptr || api.getBase == nullptr || !Try("pub::Player::GetSystem", fault, [&] { known = api.getSystem(kPilot, system); }))
        return true;  // it cannot be asked: the pilot is taken to be where they were
    if (known != 0 || system == 0) {
        book->pilotAt = 0;
        return false;
    }
    if (Try("pub::Player::GetBase", fault, [&] { known = api.getBase(kPilot, base); }) && known == 0)
        book->pilotAt = base;
    return true;
}

}  // namespace

double Milliseconds()
{
    LARGE_INTEGER now, perSecond;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&perSecond);
    return static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(perSecond.QuadPart);
}

// ---------------------------------------------------------------------------------------------
// The book
// ---------------------------------------------------------------------------------------------

BookedPrice* PriceBook::Find(uint32_t base, uint32_t good)
{
    unsigned at = (base * 2654435761u ^ good * 40503u) % kPlaces;
    while (places[at].base != 0 || places[at].good != 0) {
        if (places[at].base == base && places[at].good == good)
            return &places[at];
        at = (at + 1) % kPlaces;  // it ends: half of the places are never taken
    }
    return nullptr;
}

const BookedPrice* PriceBook::Find(uint32_t base, uint32_t good) const
{
    return const_cast<PriceBook*>(this)->Find(base, good);
}

int PriceBook::InForce(uint32_t base, uint32_t good) const
{
    const BookedPrice* const price = Find(base, good);
    return price != nullptr && price->ours && !price->doubtful && !price->stuck ? price->now : 0;
}

BookedPrice* PriceBook::Take(uint32_t base, uint32_t good)
{
    if (BookedPrice* const there = Find(base, good))
        return there;
    if (used >= kMost || (base == 0 && good == 0))
        return nullptr;
    unsigned at = (base * 2654435761u ^ good * 40503u) % kPlaces;
    while (places[at].base != 0 || places[at].good != 0)
        at = (at + 1) % kPlaces;
    places[at].base = base;
    places[at].good = good;
    ++used;
    return &places[at];
}

void PriceBook::Mark(BookedPrice* price, bool isOurs)
{
    if (price->ours == isOurs)
        return;
    if (isOurs)
        ++ours;
    price->ours = isOurs;
    if (!isOurs)
        --ours;
}

void PriceBook::Clear()
{
    for (BookedPrice& one : places)
        one = BookedPrice();
    used = ours = 0;
    pilotAt = 0;
    triedOnline = false;
}

// ---------------------------------------------------------------------------------------------
// One record in the game
// ---------------------------------------------------------------------------------------------

// The game multiplies the good's own price by this and cuts the result to whole credits. Half a credit
// above the price wanted, so that the cut gives that price however the product was rounded; a quarter where
// a half would give exactly 1, which together with other usual values makes the game do nothing.
bool MultiplierFor(float price, float ownPrice, float* multiplier)
{
    if (!(ownPrice > 0.0f) || !(price >= 1.0f && price <= kDearest))
        return false;
    *multiplier = (price + 0.5f) / ownPrice;
    if (*multiplier == 1.0f)
        *multiplier = (price + 0.25f) / ownPrice;
    return static_cast<float>(static_cast<int>(ownPrice * *multiplier)) == price;
}

bool FindRecord(const EconomyApi& api, uint32_t base, uint32_t good, BaseData** data, MarketGoodInfo* there, bool* found, CallFault* fault)
{
    *found = false;
    *data = nullptr;
    BaseDataList* bases = nullptr;
    if (!Try("BaseDataList_get", fault, [&] { bases = api.baseDataListGet(); }))
        return false;
    if (bases == nullptr)
        return true;
    if (!Try("BaseDataList::get_base_data", fault, [&] { *data = api.getBaseData(bases, base); }))
        return false;
    if (*data == nullptr)
        return true;
    const void* table = nullptr;
    if (!Try("BaseData::get_market", fault, [&] { table = api.getMarket(*data); }))
        return false;
    return table == nullptr || Try("a base's table of goods", fault, [&] { *found = ReadMarketGood(table, good, there); });
}

Written WriteRecord(const EconomyApi& api, BaseData* data, uint32_t base, const MarketGoodInfo& wanted, float ownPrice, CallFault* fault)
{
    using How = Written::How;
    float multiplier = 0.0f;
    if (!MultiplierFor(wanted.price, ownPrice, &multiplier))
        return {How::NoSuchPrice};
    if (!Try("BaseData::set_market_good", fault, [&] {
            api.setMarketGood(data, wanted.good, wanted.leastStock, wanted.stock, wanted.type, multiplier, wanted.level, wanted.standing);
        }))
        return {How::Fault};
    MarketGoodInfo after = {};
    bool found = false;
    if (!FindRecord(api, base, wanted.good, &data, &after, &found, fault))
        return {How::Fault};
    if (!found)
        return {How::Gone};
    if (Same(after, wanted))
        return {How::Right};
    return after.price != wanted.price ? Written{How::OtherPrice, after.price} : Written{How::MoreThanThePrice};
}

// Needs common.dll only: server.dll may have gone with the game that was played.
CameBack PutBack(const EconomyApi& api, PriceBook* book, BookedPrice* price, CallFault* fault)
{
    BaseData* data = nullptr;
    MarketGoodInfo there = {};
    bool found = false;
    if (!FindRecord(api, price->base, price->good, &data, &there, &found, fault)) {
        price->stuck = true;
        return CameBack::No;
    }
    const bool theirs = !found || (!price->doubtful && there.price != static_cast<float>(price->now));  // somebody else's by now
    if (!theirs && !Same(there, price->before)) {
        price->doubtful = true;  // until it has been read back
        if (WriteRecord(api, data, price->base, price->before, price->ownPrice, fault).how != Written::How::Right) {
            price->stuck = true;
            return CameBack::No;
        }
    }
    price->doubtful = price->stuck = false;
    book->Mark(price, false);
    return theirs ? CameBack::NotOurs : CameBack::Yes;
}

// ---------------------------------------------------------------------------------------------
// Everything
// ---------------------------------------------------------------------------------------------

BackStep WayBack::Step(int most, double milliseconds)
{
    BackStep step;
    if (book_->ours == 0)
        return step;
    int open = 0;  // not tried yet
    for (const BookedPrice& one : book_->places) {
        open += one.ours && !one.stuck;
        step.stuck += one.ours && one.stuck;
    }
    book_->ours = open + step.stuck;
    if (book_->ours == 0)
        return step;
    const HMODULE common = GetModuleHandleW(L"common.dll"), server = GetModuleHandleW(L"server.dll");
    if (common == nullptr) {
        book_->Clear();
        return BackStep();
    }
    EconomyApi api;
    if (FindEconomyFunctions(common, server, &api) != nullptr && FindEconomyFunctions(common, nullptr, &api) != nullptr) {
        step.waiting = open;  // it was all there when they were set: perhaps it will be again
        return step;
    }

    // The rule. With nothing left but what is stuck there is this one question in each frame, for the sake of the one more try.
    bool single = false;
    if (!Try("SinglePlayer", &step.fault, [&] { single = api.singlePlayer(); }))
        single = false;
    const bool stuckToo = !single && !book_->triedOnline;
    book_->triedOnline = !single;
    if (single && server == nullptr)
        book_->pilotAt = 0;  // it comes and goes with the games that are played
    const bool minded = single && open > 0 && server != nullptr && PilotThere(api, book_, &step.fault);

    const double started = Milliseconds();
    int tried = 0;
    bool noTime = false;
    for (int i = 0; i < PriceBook::kPlaces && (open > 0 || stuckToo) && !noTime; ++i) {
        BookedPrice& one = book_->places[at_];
        const bool here = minded && book_->pilotAt != 0 && one.base == book_->pilotAt;
        if (one.ours && !here && (!one.stuck || stuckToo)) {
            if (minded && (tried >= most || Milliseconds() - started >= milliseconds)) {
                noTime = true;
                break;  // this one is the next frame's first
            }
            ++tried;
            step.back += PutBack(api, book_, &one, &step.fault) == CameBack::Yes;
        }
        at_ = (at_ + 1) % PriceBook::kPlaces;
    }
    back_ += step.back;

    step.stuck = 0;
    for (const BookedPrice& one : book_->places) {
        step.waiting += one.ours && !one.stuck;
        step.stuck += one.ours && one.stuck;
    }
    if (noTime)
        return step;
    char text[200];
    if (back_ > 0 || step.waiting != saidWaiting_) {
        int length = _snprintf_s(text, _TRUNCATE, "economy: %d price%s put back as the game had %s", back_, back_ == 1 ? "" : "s", back_ == 1 ? "it" : "them");
        if (step.waiting > 0 && length > 0)
            _snprintf_s(text + length, sizeof(text) - static_cast<size_t>(length), _TRUNCATE, ", and %d when the pilot has left the base", step.waiting);
        back_ = 0;
        saidWaiting_ = step.waiting;
        line_(text);
    }
    if (step.stuck != saidStuck_) {
        saidStuck_ = step.stuck;
        if (step.stuck > 0) {
            _snprintf_s(text, _TRUNCATE, "economy: %d price%s could not be put back; close the game before you play online", step.stuck, step.stuck == 1 ? "" : "s");
            line_(text);
        }
    }
    return step;
}

}  // namespace tv::live
