#include "economy_run.h"

#include "probe.h"  // NameOfId

#include "config.h"
#include "data/game_data.h"
#include "data/prices_in_force.h"
#include "fldata/flhash.h"
#include "fldata/index.h"
#include "log.h"
#include "stack.h"

#include <windows.h>

#include <tuple>

namespace tv::live {
namespace {

std::unique_ptr<EconomyWriter> g_writer;  // null until the first frame with economy = on
PriceBook g_book;                         // what is set in the game, apart from the writer: it is needed when that has failed
bool g_broken = false;                    // the plugin's own code faulted

void Line(const char* text) { Log("%s", text); }

// The way back after such a fault. It is never given up: what is wrong in flight need not be wrong at the menu, and there nothing of ours may be
// left. Only, once it has faulted itself this often, it is tried once a second and no more in every frame.
WayBack g_wayBack(&g_book, &Line);
const int kMostFaults = 3;
const uint64_t kBetweenTriesMs = 1000;
int g_faultsGoingBack = 0;
uint64_t g_nextTry = 0;

// The page is told when there is something new to say, not in every frame. This asks for memory: without any it throws, and then it is all still
// to be said.
void Tell(const data::PricesSet& now)
{
    static data::PricesSet told;
    static bool toldAny = false;
    const auto all = [](const data::PricesSet& one) { return std::tie(one.state, one.version, one.set, one.leftAlone, one.later, one.stuck, one.test); };
    if (toldAny && all(told) == all(now))
        return;
    data::TellPricesSet(now);
    told = now;
    toldAny = true;
}

// For the pages, which go by what is in the game: asked of the book and not of the writer, as that may have failed.
int PriceInTheGame(uint32_t base, uint32_t good) { return g_book.InForce(base, good); }

void Run(bool overlayIsOff)
{
    if (g_writer == nullptr) {
        Log("economy: on (economy = on in the ini): prices of a single-player game are set in the running game; no file is changed, "
            "and closing the game undoes it");
        g_writer = std::make_unique<EconomyWriter>(Outside{&Line, &NameOfId, &DescribeAddress}, &g_book);
    }
    const std::shared_ptr<const EconomyPrices> prices = overlayIsOff ? nullptr : EconomyPricesForTheGame();
    g_writer->Step(prices, GetTickCount64());
    const data::PricesSet now = ForThePage(g_writer->Status(), g_cfg.testEconomyFactor != 0.0f);
    Tell(now);
    data::DecidePricesInForce(now, &PriceInTheGame);
}

int Broke(DWORD code)
{
    g_broken = true;
    Log("economy: switched off for this session: fault 0x%08lX in the plugin's own code; %d changed price%s to put back", code, g_book.ours, g_book.ours == 1 ? "" : "s");
    return EXCEPTION_EXECUTE_HANDLER;
}

int BrokeGoingBack(DWORD code)
{
    if (g_faultsGoingBack < kMostFaults) {
        ++g_faultsGoingBack;
        Log("economy: fault 0x%08lX on the way back%s", code, g_faultsGoingBack == kMostFaults ? ": tried once a second from here on; close the game before you play online" : "");
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// After such a fault, of whatever kind. There may be no memory left to tell the page with, so it is guarded by itself and counts as nothing: no
// price may miss its way home for it, and nothing may get out of here, as that would switch the window off as well. What could not be told is
// tried again with the next step.
bool g_saidNotTold = false;

void TellBroken(int toPutBack, int stuck)
{
    data::PricesSet came;
    came.state = data::PricesSet::State::Failed;
    came.set = toPutBack;
    came.stuck = stuck;
    came.test = g_cfg.testEconomyFactor != 0.0f;
    __try {
        Tell(came);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        if (!g_saidNotTold)
            Log("economy: fault 0x%08lX while telling the page Market how it stands; it is told as soon as it can be", GetExceptionCode());
        g_saidNotTold = true;
    }
}

// The writer is not run any more, nor anything else that may have been at fault: only economy_back.h, which needs no memory. What came of it is
// told when it has been done.
void GoBackAfterAFault()
{
    const uint64_t now = GetTickCount64();
    if (now < g_nextTry)
        return;
    BackStep step;
    __try {
        step = g_wayBack.Step(EconomyWriter::kPricesPerStep, EconomyWriter::kMillisecondsPerStep);
    } __except (BrokeGoingBack(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        if (g_faultsGoingBack < kMostFaults)
            return;
        g_nextTry = now + kBetweenTriesMs;
        step = BackStep();
        step.stuck = g_book.ours;
    }
    TellBroken(step.waiting, step.stuck);
}

// Then the pages are told what is still in the game: the prices of the base the pilot is docked at come last. This may be the very thing
// that was at fault, so it is guarded by itself: no price may miss its way home for it. After one fault the pages go by the files.
bool g_decidingBroke = false;

void DecideForThePages()
{
    data::PricesSet came;
    if (const std::shared_ptr<const data::PricesSet> told = data::GetPricesSet())
        came = *told;
    came.state = data::PricesSet::State::Failed;
    data::DecidePricesInForce(came, &PriceInTheGame);
}

void DecideAfterAFault()
{
    if (g_decidingBroke)
        return;
    __try {
        DecideForThePages();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        g_decidingBroke = true;
        data::GoByTheFiles();
        Log("economy: fault 0x%08lX while looking up the prices for the pages; they go by the prices of the game's files", GetExceptionCode());
    }
}

std::shared_ptr<const EconomyPrices> g_testPrices;  // made once: the factor and the files stay as they are

std::shared_ptr<const EconomyPrices> TestPrices()
{
    const fl::Index* const index = data::GetIndex();
    if (g_testPrices != nullptr || index == nullptr)
        return g_testPrices;
    auto made = std::make_shared<EconomyPrices>();
    made->alsoWhereForSale = true;
    for (size_t base = 0; base < index->markets.bases.size(); ++base) {
        const uint32_t id = fl::CreateId(index->universe.bases[base].nickname);
        for (const fl::MarketGood& line : index->markets.bases[base].goods) {
            const fl::Good& good = index->goods.goods[static_cast<size_t>(line.good)];
            if (good.category == fl::GoodCategory::Commodity)
                made->prices.push_back({id, fl::CreateId(good.nickname), static_cast<int>(fl::MovedPrice(index->PriceAt(static_cast<int>(base), line.good), g_cfg.testEconomyFactor))});
        }
    }
    Log("economy: a test: every one of the %zu prices of commodities times %g (test_economy_factor in the ini)", made->prices.size(),
        g_cfg.testEconomyFactor);
    return g_testPrices = made;
}

}  // namespace

std::shared_ptr<const EconomyPrices> EconomyPricesForTheGame()
{
    if (g_cfg.testEconomyFactor != 0.0f)
        return TestPrices();
    static std::shared_ptr<const data::PricesForTheGame> from;
    static std::shared_ptr<const EconomyPrices> prices;
    const std::shared_ptr<const data::PricesForTheGame> now = data::PricesToSet();
    if (now == from)
        return prices;
    std::shared_ptr<EconomyPrices> made;
    if (now != nullptr) {
        made = std::make_shared<EconomyPrices>();
        made->version = now->version;
        made->prices.reserve(now->prices.size());
        for (const data::PricesForTheGame::Price& one : now->prices)
            made->prices.push_back({one.baseId, one.goodId, static_cast<int>(one.price)});  // whole credits already
    }
    from = now;
    return prices = made;
}

data::PricesSet ForThePage(const EconomyStatus& status, bool test)
{
    using To = data::PricesSet::State;
    data::PricesSet came;
    switch (status.state) {
    case EconomyStatus::State::Working: came.state = To::Working; break;
    case EconomyStatus::State::Done: came.state = To::Done; break;
    case EconomyStatus::State::Off: came.state = To::Failed; break;
    case EconomyStatus::State::Waiting:
        came.state = status.waitsFor == EconomyStatus::For::TakeOff        ? To::Docked
                     : status.waitsFor == EconomyStatus::For::OwnSave      ? To::NotSaved
                     : status.waitsFor == EconomyStatus::For::Pilot        ? To::NoPilot
                     : status.waitsFor == EconomyStatus::For::SinglePlayer ? To::Multiplayer
                                                                           : To::Waiting;
        break;
    }
    came.version = status.version;
    came.set = status.changed;
    came.leftAlone = status.leftAlone;
    came.later = status.later;
    came.stuck = status.stuck;
    came.test = test;
    return came;
}

void EconomyFrame(bool overlayIsOff)
{
    if (g_cfg.economy != EconomyMode::On)
        return;
    if (g_broken) {
        GoBackAfterAFault();
        DecideAfterAFault();
        return;
    }
    __try {
        Run(overlayIsOff);
    } __except (Broke(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        TellBroken(g_book.ours, 0);
    }
}

void EconomyAsAtTheStart()
{
    g_writer.reset();
    g_book.Clear();
    g_wayBack = WayBack(&g_book, &Line);
    g_broken = false;
    g_faultsGoingBack = 0;
    g_nextTry = 0;
    g_saidNotTold = false;
    g_decidingBroke = false;
    g_testPrices.reset();
}

}  // namespace tv::live