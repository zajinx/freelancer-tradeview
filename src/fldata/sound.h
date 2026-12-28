#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "universe.h"

namespace fl {

// A sound in memory, as plain samples.
struct Sound {
    int rate = 0;                   // samples a second, per channel
    int channels = 0;               // 1 or 2
    std::vector<int16_t> samples;   // interleaved
    double Seconds() const;
};

// A WAV file's bytes to samples. Plain PCM (8 or 16 bit) is read directly; MPEG Layer 3 in a WAV
// goes through Windows' own decoder. Anything else, or anything damaged, is refused with a reason.
// `maxSeconds` bounds what is decoded: a longer sound is cut there.
//
// An MPEG Layer 3 sound comes back without the silence its encoder put in front (about 55 ms in
// the game's files), so that a click is heard when it is played: the files say how much to drop.
bool DecodeWav(std::string_view bytes, Sound* out, std::string* error, double maxSeconds = 4.0);
bool LoadWav(const std::filesystem::path& file, Sound* out, std::string* error, double maxSeconds = 4.0);

// The sound files that freelancer.ini's [Data] sounds lists name, by nickname.
struct SoundNames {
    // The file a nickname stands for (any case); an empty path if no list has it.
    std::filesystem::path Find(std::string_view nickname) const;
    std::vector<std::string> warnings;
    // nickname (lower-cased) to file; filled by LoadSoundNames
    std::unordered_map<std::string, std::filesystem::path> files;
    // nickname (lower-cased) to the list's attenuation, as written; filled by LoadSoundNames
    std::unordered_map<std::string, double> attenuation;
    // How much quieter than recorded the game plays a sound (any case); 0 where the list gives
    // none or the nickname is unknown. See VolumeFor.
    double Attenuation(std::string_view nickname) const;
};
// Reads [Data] sounds out of <files.exeDir>\freelancer.ini and then each list. A list that
// cannot be read is a warning. Where two lists have the same nickname, the first one counts, for
// the attenuation too.
// Whether the sound files themselves are there is not checked.
void LoadSoundNames(const GameFiles& files, SoundNames* out);

// How loud a sound with this attenuation plays, as the factor MakeWav takes: 1 for 0, less below
// it, never above 1.
double VolumeFor(double attenuation);

// A complete 16-bit PCM WAV file in memory holding the sound at a volume from 0 (silent: every
// sample 0, same length) to 1 (as recorded): what PlaySound(SND_MEMORY) takes. Empty if `sound`
// has no rate, or not 1 or 2 channels.
std::string MakeWav(const Sound& sound, double volume);

}  // namespace fl
