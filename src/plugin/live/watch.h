// The probe itself: one reading of the pilot's live state, and which of it is news.
// Knows nothing of the rest of the plugin, so that the unit tests can run it against stand-ins.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace tv::live {

struct Api;

// What the watch needs from around it.
struct Outside {
    void (*line)(const char* text);     // writes one line to the log
    std::string (*nameOf)(uint32_t id); // the nickname an id was made from; empty if not known
    const char* (*place)(const void* address, char* buffer, size_t size);  // "server.dll+0x1234"
};

class Watch {
public:
    explicit Watch(const Outside& outside) : outside_(outside) {}

    // One reading. To be called on the thread the game draws on, about once a second.
    void Read();

    bool IsOff() const { return off_; }

private:
    template <class Call>
    bool Ask(const char* function, const Call& call);
    void SwitchOff(const std::string& why);
    void Wait(const std::string& why);
    void ReadPilot(const Api& api, uint32_t system);
    bool ReadStanding(const Api& api);
    bool ReadMarket(const Api& api, uint32_t base);
    bool ReadCargo(const Api& api);
    void Tell(const char* key, const std::string& value, const std::string& note = std::string(),
              const std::string& which = std::string());
    void TellId(const char* key, uint32_t id, const char* whenZero);

    Outside outside_;
    bool off_ = false;
    std::string waiting_;                        // why there was nothing to read last time; empty if there was
    std::map<std::string, std::string> said_;    // what the log says already, per value
    std::set<uint32_t> held_;                    // the goods that were in the hold last time
    unsigned readings_ = 0;                      // of this pilot
    double slowestMs_ = 0.0;
};

}  // namespace tv::live
