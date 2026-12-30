// Hands the running single-player game a list of waypoints, in place of those its player has set there, and takes it out again.
// Only at the player's word: nothing in here calls the game's ReturnBestPath but Set and Empty, and they are what a press
// of a button on the Map comes to (waypoints_run.h). Knows nothing of the rest of the plugin, so that the unit tests can run it against stand-ins.
//
// The game keeps that list in its memory only: no save holds it, and nothing has to be put back. It is gone when a game is loaded or left,
// and when a mission puts its own objectives there. That the plugin has set it is forgotten then, so that it never empties a
// list that is not its own. A load is told by a frame without a pilot, or by the pilot being where nobody flies to from one frame to
// the next. One that puts them from space into space between two frames would be missed.
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "fldata/waypoints.h"
#include "watch.h"  // Outside
#include "waypoints_decls.h"
#include "waypoints_run.h"  // WaypointsState

namespace tv::live {

struct WaypointsApi {
    decltype(&pub::SinglePlayer) singlePlayer = nullptr;
    decltype(&pub::Player::GetSystem) getSystem = nullptr;
    decltype(&pub::Player::GetBase) getBase = nullptr;
    decltype(&pub::Player::GetMsnID) getMsnId = nullptr;
    decltype(&pub::Player::ReturnBestPath) returnBestPath = nullptr;
};

struct WaypointsFunction {
    const char* exportName;  // as server.dll exports it
    const char* signature;   // what undname makes of that name
    void (*keep)(WaypointsApi* api, FARPROC found);
};
extern const WaypointsFunction kWaypointsFunctions[];
extern const int kWaypointsFunctionCount;

// Null if all are there, otherwise the name of the first that is not.
const char* FindWaypointsFunctions(HMODULE server, WaypointsApi* api);

class Waypoints {
public:
    using State = WaypointsState;
    enum class Answer {
        Set,
        Emptied,
        NotSet,        // see GetState()
        NothingOfOurs, // to take out
    };
    // While nothing of ours is in the game; otherwise every look counts, so that a game loaded in between is not missed.
    static constexpr uint64_t kBetweenLooksMs = 250;

    explicit Waypoints(const Outside& outside) : outside_(outside) {}

    // Asks the game how it stands. On the thread it draws on. `now` is GetTickCount64().
    void Look(uint64_t now);
    // Both ask it again first.
    Answer Set(const std::vector<fl::Waypoint>& points, const std::vector<std::string>& names);
    Answer Empty();

    State GetState() const { return state_; }
    bool Ours() const { return ours_; }              // the list in the game was set here, as far as anybody can know
    uint32_t DockedAt() const { return dockedAt_; }  // CreateId of the base; 0 in space, or if it is not known
    uint32_t System() const { return system_; }      // CreateId of the system the pilot is in; 0 if there is none, or it is not known

private:
    template <class Call>
    bool Ask(const char* function, const Call& call);
    void Fail(const std::string& why);
    std::string WhyNot() const;  // in the log's words, for any state but Ready
    void LetGo(const std::string& why);
    void Learn(WaypointsApi* api);
    bool Hand(const WaypointsApi& api, std::vector<unsigned char> packet);

    Outside outside_;
    State state_ = State::NotAsked;
    bool ours_ = false;
    uint32_t dockedAt_ = 0, system_ = 0;
    unsigned int mission_ = 0;
    uint64_t nextLook_ = 0;
};

}  // namespace tv::live
