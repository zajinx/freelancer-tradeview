#include "waypoints.h"

#include "game_api.h"

#include <cstdarg>
#include <cstdio>
#include <type_traits>
#include <utility>

namespace tv::live {
namespace {

const unsigned int kPilot = 1;     // see watch.cpp
const size_t kMostNamesTold = 12;  // in one line of the log

std::string Text(const char* format, ...)
{
    char text[512];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, _TRUNCATE, format, args);
    va_end(args);
    return text;
}

template <auto Slot>
void Keep(WaypointsApi* api, FARPROC found)
{
    using Pointer = std::remove_reference_t<decltype(api->*Slot)>;
    api->*Slot = reinterpret_cast<Pointer>(found);
}

}  // namespace

// The name, then what undname.exe prints for it; see game_api.cpp.
const WaypointsFunction kWaypointsFunctions[] = {
    {"?SinglePlayer@pub@@YA_NXZ", "bool __cdecl pub::SinglePlayer(void)", &Keep<&WaypointsApi::singlePlayer>},
    {"?GetSystem@Player@pub@@YAHABIAAI@Z", "int __cdecl pub::Player::GetSystem(unsigned int const &,unsigned int &)", &Keep<&WaypointsApi::getSystem>},
    {"?GetBase@Player@pub@@YAHABIAAI@Z", "int __cdecl pub::Player::GetBase(unsigned int const &,unsigned int &)", &Keep<&WaypointsApi::getBase>},
    {"?GetMsnID@Player@pub@@YAHIAAI@Z", "int __cdecl pub::Player::GetMsnID(unsigned int,unsigned int &)", &Keep<&WaypointsApi::getMsnId>},
    {"?ReturnBestPath@Player@pub@@YAHIPAEH@Z", "int __cdecl pub::Player::ReturnBestPath(unsigned int,unsigned char *,int)",
     &Keep<&WaypointsApi::returnBestPath>},
};
const int kWaypointsFunctionCount = static_cast<int>(sizeof(kWaypointsFunctions) / sizeof(kWaypointsFunctions[0]));

const char* FindWaypointsFunctions(HMODULE server, WaypointsApi* api)
{
    for (const WaypointsFunction& function : kWaypointsFunctions) {
        const FARPROC found = GetProcAddress(server, function.exportName);
        if (found == nullptr)
            return function.exportName;
        function.keep(api, found);
    }
    return nullptr;
}

void Waypoints::Fail(const std::string& why)
{
    state_ = State::Off;
    ours_ = false;
    outside_.line(("waypoints: off for this session: " + why).c_str());
}

std::string Waypoints::WhyNot() const
{
    switch (state_) {
    case State::Nobody: return "no pilot is in the game";
    case State::OtherPlayers: return "this is not a single-player game";
    case State::Mission: return Text("mission %u is active", mission_);
    case State::NotOffered: return "this version of the game does not offer them";
    default: return "they are off";
    }
}

void Waypoints::LetGo(const std::string& why)
{
    if (ours_)
        outside_.line(("waypoints: those in the game are not counted as ours any more: " + why).c_str());
    ours_ = false;
}

template <class Call>
bool Waypoints::Ask(const char* function, const Call& call)
{
    Fault fault;
    if (Guarded(call, &fault))
        return true;
    char place[MAX_PATH + 32];
    Fail(Text("fault 0x%08lX at %s in %s", fault.code, outside_.place(fault.address, place, sizeof(place)), function));
    return false;
}

// Everything is looked up and asked anew: the game unloads server.dll between two games.
void Waypoints::Learn(WaypointsApi* api)
{
    const uint32_t wasDockedAt = std::exchange(dockedAt_, 0), wasIn = std::exchange(system_, 0);
    mission_ = 0;
    const auto stands = [this](State state) {
        state_ = state;
        if (state != State::Ready)
            LetGo(WhyNot());
    };
    const HMODULE server = GetModuleHandleW(L"server.dll");
    if (server == nullptr)
        return stands(State::Nobody);
    if (const char* const missing = FindWaypointsFunctions(server, api)) {
        outside_.line(Text("waypoints: this version of the game does not offer them: server.dll has no '%s'", missing).c_str());
        return stands(State::NotOffered);
    }
    // ReturnBestPath looks at nothing: without a server behind it, it would fault. So first there has to be a pilot.
    bool singlePlayer = false;
    unsigned int system = 0, base = 0;
    int result = 0;
    if (!Ask("pub::SinglePlayer", [&] { singlePlayer = api->singlePlayer(); }))
        return;
    if (!singlePlayer)
        return stands(State::OtherPlayers);
    if (!Ask("pub::Player::GetSystem", [&] { result = api->getSystem(kPilot, system); }))
        return;
    if (result != 0 || system == 0)
        return stands(State::Nobody);
    if (!Ask("pub::Player::GetBase", [&] { result = api->getBase(kPilot, base); }))
        return;
    dockedAt_ = result == 0 ? base : 0;
    system_ = system;
    // While ours are in the game this is asked in every frame. A ship leaves a base into space, and jumps from space into space.
    if (ours_ && ((wasDockedAt != 0 && dockedAt_ != 0 && dockedAt_ != wasDockedAt) || (system_ != wasIn && (wasDockedAt != 0 || dockedAt_ != 0))))
        LetGo("another game has been loaded");
    if (!Ask("pub::Player::GetMsnID", [&] { api->getMsnId(kPilot, mission_); }))  // it answers 0 whatever happens
        return;
    stands(mission_ != 0 ? State::Mission : State::Ready);
}

void Waypoints::Look(uint64_t now)
{
    if (state_ == State::NotOffered || state_ == State::Off || (!ours_ && now < nextLook_))
        return;
    nextLook_ = now + kBetweenLooksMs;
    WaypointsApi api;
    Learn(&api);
}

// The game copies the bytes before it comes back, and puts the points on its map a frame later.
bool Waypoints::Hand(const WaypointsApi& api, std::vector<unsigned char> packet)
{
    int result = 0;
    unsigned char* const data = packet.data();
    const int size = static_cast<int>(packet.size());
    if (!Ask("pub::Player::ReturnBestPath", [&] { result = api.returnBestPath(kPilot, data, size); }))
        return false;
    if (result == 0)
        return true;
    Fail(Text("pub::Player::ReturnBestPath gave %d", result));
    return false;
}

Waypoints::Answer Waypoints::Set(const std::vector<fl::Waypoint>& points, const std::vector<std::string>& names)
{
    WaypointsApi api;
    if (state_ != State::NotOffered && state_ != State::Off)
        Learn(&api);
    std::vector<unsigned char> packet = fl::WaypointsPacket(points);
    if (state_ != State::Ready || points.empty() || packet.empty()) {
        outside_.line(("waypoints: not set: " + (state_ == State::Ready ? std::string("there are none, or too many") : WhyNot())).c_str());
        return Answer::NotSet;
    }
    if (!Hand(api, std::move(packet)))
        return Answer::NotSet;
    ours_ = true;
    std::string told;
    for (size_t i = 0; i < names.size() && i < kMostNamesTold; ++i)
        told += (i == 0 ? ": " : ", ") + names[i];
    if (names.size() > kMostNamesTold)
        told += Text(" and %u more", static_cast<unsigned>(names.size() - kMostNamesTold));
    outside_.line((Text("waypoints: %u handed to the game", static_cast<unsigned>(points.size())) + told).c_str());
    return Answer::Set;
}

Waypoints::Answer Waypoints::Empty()
{
    if (!ours_)
        return Answer::NothingOfOurs;
    WaypointsApi api;
    Learn(&api);
    if (state_ == State::Off)
        return Answer::NotSet;
    if (!ours_) {
        outside_.line("waypoints: nothing to take out: the game has let go of them itself");
        return Answer::NothingOfOurs;
    }
    if (!Hand(api, fl::WaypointsPacket({})))
        return Answer::NotSet;
    ours_ = false;
    outside_.line("waypoints: taken out of the game");
    return Answer::Emptied;
}

}  // namespace tv::live
