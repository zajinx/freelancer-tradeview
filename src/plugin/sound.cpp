#include "sound.h"

#include <windows.h>
#include <mmsystem.h>

#include <atomic>

#include "config.h"
#include "log.h"
#include "stack.h"

namespace tv::sound {
namespace {

const char* const kCueNames[data::kCueCount] = {"open", "close", "tab", "select", "hover"};

HANDLE g_wake = nullptr;
std::atomic<int> g_wanted{-1};           // the cue to play next; the newest request wins
std::atomic<bool> g_off{false};          // Windows refused once: stay quiet for the session
std::atomic<ULONGLONG> g_busyUntil{0};   // when the sound now playing ends
bool g_started = false;                  // drawing thread only
bool g_logged[data::kCueCount] = {};     // sound thread only

void PlayNow(int cue)
{
    if (g_cfg.testFaultStack != 0)
        RunOutOfStack("the sounds");
    const data::SoundSet* set = data::GetSounds();
    if (set == nullptr || cue < 0 || cue >= data::kCueCount || set->wav[cue].empty())
        return;
    // The bytes stay where they are for the rest of the session, which SND_ASYNC needs.
    if (!PlaySoundA(set->wav[cue].data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) {
        g_off.store(true);
        Log("sound: Windows would not play the '%s' sound (error %lu); the window stays silent", kCueNames[cue], GetLastError());
        return;
    }
    if (!g_logged[cue]) {
        g_logged[cue] = true;
        Log("sound: '%s' played for the first time (%u ms, %u bytes)", kCueNames[cue], set->milliseconds[cue],
            static_cast<unsigned>(set->wav[cue].size()));
    }
}

// The sound device belongs to Windows and its drivers: a fault in there must not reach the game.
void PlayGuarded(int cue)
{
    __try {
        PlayNow(cue);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        g_off.store(true);
        Log("sound: fault while playing; the window stays silent");
    }
}

DWORD WINAPI Player(void*)
{
    KeepRoomForTheEnd();
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        const int cue = g_wanted.exchange(-1);
        if (cue >= 0 && !g_off.load()) {
            PlayGuarded(cue);
            if (g_cfg.testFaultStack != 0)
                PlayGuarded(cue);  // the same fault again has to be caught as well
        }
    }
}

}  // namespace

void Play(data::Cue cue)
{
    if (!g_cfg.sounds || g_off.load())
        return;
    if (g_cfg.testSoundSilent)
        Log("sound: asked for '%s'", kCueNames[static_cast<int>(cue)]);  // self-test only: which sound, and when
    const data::SoundSet* set = data::GetSounds();
    const int which = static_cast<int>(cue);
    if (set == nullptr || set->wav[which].empty())
        return;
    const ULONGLONG now = GetTickCount64();
    if (cue == data::Cue::Hover && now < g_busyUntil.load())
        return;
    if (!g_started) {
        g_started = true;
        g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        const HANDLE thread = g_wake != nullptr ? CreateThread(nullptr, 0, &Player, nullptr, 0, nullptr) : nullptr;
        if (thread == nullptr) {
            g_off.store(true);
            Log("sound: the thread that plays the sounds could not be started; the window stays silent");
            return;
        }
        CloseHandle(thread);
    }
    g_busyUntil.store(now + set->milliseconds[which]);
    g_wanted.store(which);
    SetEvent(g_wake);
}

}  // namespace tv::sound
