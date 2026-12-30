// Sets the economy's prices in the running single-player game, and puts the game's own back.
//
// It changes one thing: the price of a good at a base that trades it already, in the memory of the
// running game, through a function common.dll exports. Nothing is written to a file; closing the game
// undoes all of it. Knows nothing of the rest of the plugin, so that the unit tests can run it against
// stand-ins.
//
// When: only while SinglePlayer() says yes and the server knows a pilot. Never at the base the pilot is docked at: its
// trader copied the prices when the pilot came in, by docking or because a game was loaded there, and one set
// meanwhile would only make the trader and the good's information card disagree. So what is in the game for that base is always
// what its trader asks, and it gets its new prices as soon as the pilot has left it. All the others get theirs at once.
//
// And only once the game being played has made a save of its own. The list is that of the newest save, and the game that was loaded may
// be an older one: with the newest one's prices it would sell in a shortage it has not come to, and loading could pay more than
// playing. So each time a pilot comes into the game, nothing is set until there is another list than the one that was there then. The game
// also saves as it is left at a base, and the list of that may come when the next game is there already: so none counts that comes within
// ten seconds of the end of the one before.
//
// Back: what the economy lets go of, and everything as soon as the pilot is gone, when the game is no longer a single-player one, when there
// is no list any more, and when something fails. In economy_back.h is the one rule for all of these.
//
// A jump is none of that: the server has the pilot in the old system until it has them in the new one. In a single-player game it has them
// nowhere only when they leave the game or load another, for which the game stops the server, unloads it and starts it again. The loading
// screen is drawn anew whenever a twentieth of a second has gone by, so there is a frame of ours in between (the files of HD Edition 0.7.1,
// read and not run).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "economy_back.h"
#include "watch.h"  // Outside

namespace tv::live {

// What the economy asks for: one entry per base and good whose price is not at rest. Whatever is not in
// the list is at rest. The ids are fl::CreateId of the nicknames.
struct EconomyPrice {
    uint32_t base = 0;
    uint32_t good = 0;
    int price = 0;  // to charge, in whole credits
};
struct EconomyPrices {
    std::vector<EconomyPrice> prices;
    // The maker's own number: another one for every save the game makes. 0: the list has nothing to do with any save, and is set in
    // whatever game is played (that of a test).
    int version = 0;
    // Only for the list of a test. No other price is set where the good can be bought: buying it before that price rises and selling it back
    // after would pay without a flight. The economy leaves such prices out (fldata/economy.h), and the writer goes by what the running game says.
    bool alsoWhereForSale = false;
};

// How far the writer is, for the Market page.
struct EconomyStatus {
    enum class State { Waiting, Working, Done, Off };
    // What is waited for. Prices: a list; what is still in the game (`changed`) is put back. TakeOff: everything is set but at the base the
    // pilot is docked at. OwnSave: the game being played has to save first.
    enum class For { Nothing, Prices, TakeOff, OwnSave, Pilot, SinglePlayer, Other };
    State state = State::Waiting;
    For waitsFor = For::Prices;
    int version = 0;    // of the list all this is about: the one begun last, which need not be the newest there is
    int changed = 0;    // prices in the game that are the economy's just now, each read back. Off: that are still to be put back
    int leftAlone = 0;  // of the last list: could not be set, which is no fault
    int later = 0;      // of the last list: at the base the pilot is docked at, whose trader asks another price until the pilot has left
    int stuck = 0;      // Off: were set and could not be put back; they stay until the game is closed
    std::string why;    // Waiting and Off: the reason, as in the log
};

class EconomyWriter {
public:
    static constexpr int kPricesPerStep = 64;          // looked at in one frame at the most
    static constexpr double kMillisecondsPerStep = 1;  // and no new one is begun after this long
    static constexpr uint64_t kBetweenLooksMs = 250;   // while nothing of ours is in the game; otherwise every frame has a look
    static constexpr uint64_t kSaveToListMs = 10000;   // from a save to its list: it takes 1 to 3 seconds

    // `book` is where what is set gets written down; without one the writer has its own.
    explicit EconomyWriter(const Outside& outside, PriceBook* book = nullptr);

    // One step, once per frame on the thread the game draws on. `prices` is the list in force, null for
    // none; a new list is a new object. `now` is GetTickCount64().
    void Step(const std::shared_ptr<const EconomyPrices>& prices, uint64_t now);

    // Something failed, and there is nothing left that is still to be put back.
    bool IsOff() const { return off_; }
    const EconomyStatus& Status() const { return status_; }
    // The price the writer set and read back; 0 where the game's own is in force. At the base the pilot is docked at it is what the
    // trader asks, at all others what he will ask who is there next.
    int PriceInForce(uint32_t base, uint32_t good) const;

private:
    enum class Result { Right, Set, PutBack, LeftAlone, Later, Failed };

    template <class Call>
    bool Ask(const char* function, const Call& call);
    void Fail(const std::string& why);
    bool FailIn(const CallFault& fault);
    void Wait(EconomyStatus::For what, const std::string& why);
    void GoBack();
    void Begin(const std::shared_ptr<const EconomyPrices>& prices);
    void Work(const EconomyApi& api, uint32_t pilotAt);
    void Finish();
    void Gone(uint64_t now);
    bool OfThisGame(const EconomyPrices& prices, uint64_t now);
    Result SetOne(const EconomyApi& api, uint32_t base, uint32_t good, int price, bool mayChange);
    Result PutOneBack(const EconomyApi& api, BookedPrice* price);
    Result LeaveAlone(uint32_t base, uint32_t good, const char* why);
    void TellDocked(uint32_t base);
    std::string Name(uint32_t id) const;

    Outside outside_;
    std::unique_ptr<PriceBook> own_;
    PriceBook* book_;
    WayBack back_;
    bool off_ = false;
    bool failed_ = false;           // nothing is set any more; what was changed is being put back
    uint64_t nextLook_ = 0;
    uint32_t dockedAt_ = 0;

    // Whether the list is this game's own.
    bool pilotThere_ = false;
    bool saved_ = false;            // it is: the game has saved since the pilot came into it
    int first_ = 0;                 // the version that was there then; 0: there was none yet
    uint64_t goneSince_ = 0;        // when the one before left

    // The list being worked through, a few prices a step.
    std::shared_ptr<const EconomyPrices> list_;
    unsigned pass_ = 0;
    bool begun_ = false;         // with this pilot
    bool finished_ = false;
    size_t next_ = 0;            // in the list
    int letGo_ = 0;              // in the book, once the list is through: what was changed and is not in the list any more
    int set_ = 0, putBack_ = 0, right_ = 0, leftAlone_ = 0, later_ = 0, steps_ = 0;
    uint32_t laterAt_ = 0;       // the base of those
    bool laterAtMore_ = false;   // the pilot docked at one, took off and docked at another while the list was on its way
    std::string firstLeft_;
    double slowestMs_ = 0.0;
    std::string waiting_;
    EconomyStatus status_;
};

}  // namespace tv::live
