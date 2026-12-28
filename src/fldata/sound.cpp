#include "sound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>

#include "ini_reader.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

constexpr size_t kMaxFileSize = 16u * 1024 * 1024;  // the longest piece of music the game has is 5 MB
constexpr double kMaxSeconds = 600.0;               // whatever the caller asks for
constexpr uint32_t kMinRate = 1000, kMaxRate = 192000;
constexpr size_t kPcmFormatSize = 16;               // the part of a "fmt " chunk that every kind has
constexpr size_t kLayer3FormatSize = 30;            // MPEGLAYER3WAVEFORMAT

bool Refuse(Sound* out, std::string* error, const std::string& why)
{
    *out = Sound();
    if (error != nullptr)
        *error = why;
    return false;
}

uint16_t U16(std::string_view bytes, size_t at)
{
    uint16_t value;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

uint32_t U32(std::string_view bytes, size_t at)
{
    uint32_t value;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

// The chunks of a WAV file that matter here, up to and including its data; each is empty if the
// file has none.
struct Chunks {
    std::string_view format;
    std::string_view fact;  // how many samples the sound has, for the packed kinds
    std::string_view trim;  // the game's own: how many samples to drop from the start of an MP3 sound
    std::string_view data;
};

// False if the file ends inside a chunk.
bool FindChunks(std::string_view bytes, Chunks* out)
{
    size_t at = 12;
    while (bytes.size() - at >= 8) {
        const std::string_view name = bytes.substr(at, 4);
        const size_t size = U32(bytes, at + 4);
        at += 8;
        if (size > bytes.size() - at)
            return false;
        const std::string_view content = bytes.substr(at, size);
        if (name == "data") {
            out->data = content;
            return true;
        }
        std::string_view* wanted = name == "fmt " ? &out->format : name == "fact" ? &out->fact : name == "trim" ? &out->trim : nullptr;
        if (wanted != nullptr && wanted->empty())
            *wanted = content;
        // A chunk of odd size is followed by one byte that is not counted.
        at = std::min(bytes.size(), at + size + (size & 1));
    }
    return at == bytes.size();
}

// The most samples per channel to hand out.
size_t LongestAllowed(double maxSeconds, uint32_t rate)
{
    if (!(maxSeconds > 0.0))  // also when it is not a number
        return 0;
    return static_cast<size_t>(std::min(maxSeconds, kMaxSeconds) * rate);
}

void ReadPcm(std::string_view data, int bits, size_t frames, Sound* out)
{
    const size_t count = frames * static_cast<size_t>(out->channels);
    out->samples.resize(count);
    if (count == 0)
        return;
    if (bits == 16) {
        std::memcpy(out->samples.data(), data.data(), count * sizeof(int16_t));
    } else {
        // Samples of 8 bits go from 0 to 255, with silence at 128.
        for (size_t i = 0; i < count; ++i)
            out->samples[i] = static_cast<int16_t>((static_cast<uint8_t>(data[i]) - 128) * 256);
    }
}

// One run of a Windows decoder ("Audio Compression Manager"), closed again however it ends.
class Decoder {
public:
    Decoder() : in_(4096), out_(65536) {}
    ~Decoder()
    {
        if (prepared_) {
            // Windows wants to see the lengths it was given at the start.
            header_.cbSrcLength = static_cast<DWORD>(in_.size());
            header_.cbDstLength = static_cast<DWORD>(out_.size());
            acmStreamUnprepareHeader(stream_, &header_, 0);
        }
        if (stream_ != nullptr)
            acmStreamClose(stream_, 0);
    }
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    // `format` is the file's "fmt " chunk. The sound comes out as 16-bit samples with the same
    // rate and channels.
    MMRESULT Open(std::string_view format)
    {
        format_.assign(format.begin(), format.end());
        WAVEFORMATEX* source = reinterpret_cast<WAVEFORMATEX*>(format_.data());
        WAVEFORMATEX plain = {};
        plain.wFormatTag = WAVE_FORMAT_PCM;
        plain.nChannels = source->nChannels;
        plain.nSamplesPerSec = source->nSamplesPerSec;
        plain.wBitsPerSample = 16;
        plain.nBlockAlign = static_cast<WORD>(plain.nChannels * 2);
        plain.nAvgBytesPerSec = plain.nSamplesPerSec * plain.nBlockAlign;
        // Not in real time: a decoder may take longer over a sound than the sound lasts.
        const MMRESULT result = acmStreamOpen(&stream_, nullptr, source, &plain, nullptr, 0, 0, ACM_STREAMOPENF_NONREALTIME);
        if (result != MMSYSERR_NOERROR) {
            stream_ = nullptr;
            return result;
        }
        header_.cbStruct = sizeof(header_);
        header_.pbSrc = in_.data();
        header_.cbSrcLength = static_cast<DWORD>(in_.size());
        header_.pbDst = out_.data();
        header_.cbDstLength = static_cast<DWORD>(out_.size());
        const MMRESULT prepared = acmStreamPrepareHeader(stream_, &header_, 0);
        prepared_ = prepared == MMSYSERR_NOERROR;
        return prepared;
    }

    // Decodes `data`, drops the first `skip` samples (of all channels together) and puts at most
    // `most` of what follows into `samples`.
    MMRESULT Run(std::string_view data, size_t skip, size_t most, std::vector<int16_t>* samples)
    {
        size_t at = 0;
        DWORD start = ACM_STREAMCONVERTF_START;
        while (samples->size() < most) {
            const size_t length = std::min(in_.size(), data.size() - at);
            const bool last = length == data.size() - at;
            if (length != 0)
                std::memcpy(in_.data(), data.data() + at, length);
            header_.cbSrcLength = static_cast<DWORD>(length);
            header_.cbSrcLengthUsed = 0;
            header_.cbDstLengthUsed = 0;
            const MMRESULT result = acmStreamConvert(stream_, &header_, start | (last ? ACM_STREAMCONVERTF_END : ACM_STREAMCONVERTF_BLOCKALIGN));
            if (result != MMSYSERR_NOERROR)
                return result;
            start = 0;
            const size_t used = std::min<size_t>(header_.cbSrcLengthUsed, length);
            const size_t got = std::min<size_t>(header_.cbDstLengthUsed, out_.size()) / sizeof(int16_t);
            if (used == 0 && got == 0)
                break;  // it took nothing and gave nothing, so asking again would change nothing
            at += used;

            const size_t dropped = std::min(skip, got);
            skip -= dropped;
            const size_t kept = std::min(got - dropped, most - samples->size());
            const size_t before = samples->size();
            samples->resize(before + kept);
            if (kept != 0)
                std::memcpy(samples->data() + before, out_.data() + dropped * sizeof(int16_t), kept * sizeof(int16_t));
        }
        return MMSYSERR_NOERROR;
    }

private:
    std::vector<BYTE> format_, in_, out_;
    HACMSTREAM stream_ = nullptr;
    ACMSTREAMHEADER header_ = {};
    bool prepared_ = false;
};

bool ReadLayer3(const Chunks& chunks, size_t most, Sound* out, std::string* error)
{
    // An encoder puts a little silence in front of a sound and fills up its last block. The game's
    // files say how much in "trim" and "fact" (both in samples per channel), and the game leaves
    // it out as well; for a click it would be a delay that can be heard.
    size_t skip = 0;
    if (chunks.trim.size() >= 4) {
        const uint32_t trim = U32(chunks.trim, 0);
        if (trim > static_cast<uint32_t>(out->rate))
            return Refuse(out, error, "it says to drop more than a second from its start");
        skip = trim;
    }
    if (chunks.fact.size() >= 4 && U32(chunks.fact, 0) != 0)
        most = std::min<size_t>(most, U32(chunks.fact, 0));

    Decoder decoder;
    const MMRESULT opened = decoder.Open(chunks.format);
    if (opened == ACMERR_NOTPOSSIBLE || opened == MMSYSERR_NODRIVER)
        return Refuse(out, error, "no decoder on this Windows takes its MPEG Layer 3 format");
    if (opened != MMSYSERR_NOERROR)
        return Refuse(out, error, "Windows' MPEG Layer 3 decoder could not be started (error " + std::to_string(opened) + ")");

    const size_t channels = static_cast<size_t>(out->channels);
    const MMRESULT ran = decoder.Run(chunks.data, skip * channels, most * channels, &out->samples);
    if (ran != MMSYSERR_NOERROR)
        return Refuse(out, error, "Windows' MPEG Layer 3 decoder gave up on it (error " + std::to_string(ran) + ")");
    out->samples.resize(out->samples.size() / channels * channels);
    if (out->samples.empty())
        return Refuse(out, error, "no sound could be decoded from its MPEG Layer 3 data");
    return true;
}

// Paths in the ini files are Latin-1 bytes with backslashes, relative to the data folder.
fs::path InFolder(const fs::path& folder, std::string_view relative)
{
    std::wstring wide;
    wide.reserve(relative.size());
    for (const char c : relative)
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return (folder / fs::path(wide)).lexically_normal();
}

void Append(std::string* out, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out->push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
}

}  // namespace

// --- reading ----------------------------------------------------------------------------------
double Sound::Seconds() const
{
    if (rate <= 0 || channels <= 0)
        return 0.0;
    return static_cast<double>(samples.size() / static_cast<size_t>(channels)) / rate;
}

bool DecodeWav(std::string_view bytes, Sound* out, std::string* error, double maxSeconds)
{
    *out = Sound();
    if (error != nullptr)
        error->clear();
    if (bytes.size() < 12 || bytes.substr(0, 4) != "RIFF" || bytes.substr(8, 4) != "WAVE")
        return Refuse(out, error, "not a WAV file");

    Chunks chunks;
    if (!FindChunks(bytes, &chunks))
        return Refuse(out, error, "the file is cut short");
    if (chunks.data.empty())
        return Refuse(out, error, "it holds no sound data");
    if (chunks.format.data() == nullptr)
        return Refuse(out, error, "its sound data comes without saying its format");
    if (chunks.format.size() < kPcmFormatSize)
        return Refuse(out, error, "its format is cut short");

    const uint32_t tag = U16(chunks.format, 0), channels = U16(chunks.format, 2), rate = U32(chunks.format, 4);
    const uint32_t bytesPerSecond = U32(chunks.format, 8), align = U16(chunks.format, 12), bits = U16(chunks.format, 14);
    if (tag != WAVE_FORMAT_PCM && tag != WAVE_FORMAT_MPEGLAYER3)
        return Refuse(out, error, "a sound format that is not read (format " + std::to_string(tag) + "; plain PCM and MPEG Layer 3 are)");
    if (channels != 1 && channels != 2)
        return Refuse(out, error, "a sound with " + std::to_string(channels) + " channels (only 1 or 2 are read)");
    if (rate < kMinRate || rate > kMaxRate)
        return Refuse(out, error, "a sound with " + std::to_string(rate) + " samples a second (1000 to 192000 are read)");
    const size_t most = LongestAllowed(maxSeconds, rate);
    if (most == 0)
        return Refuse(out, error, "no length of sound was asked for");
    out->rate = static_cast<int>(rate);
    out->channels = static_cast<int>(channels);

    if (tag == WAVE_FORMAT_PCM) {
        if (bits != 8 && bits != 16)
            return Refuse(out, error, "PCM samples of " + std::to_string(bits) + " bits (8 and 16 are read)");
        if (align != channels * bits / 8)
            return Refuse(out, error, "its format does not add up (" + std::to_string(align) + " bytes for a sample of every channel)");
        const size_t frames = std::min<size_t>(chunks.data.size() / align, most);
        if (frames == 0)
            return Refuse(out, error, "it holds no sound data");
        ReadPcm(chunks.data, static_cast<int>(bits), frames, out);
        return true;
    }

    // The format goes to the decoder as it is, so it has to be whole: a decoder reads as much
    // after the first 18 bytes as the 16-bit number at 16 says.
    if (chunks.format.size() < kLayer3FormatSize || U16(chunks.format, 16) < kLayer3FormatSize - 18 || U16(chunks.format, 16) > chunks.format.size() - 18)
        return Refuse(out, error, "its format is cut short");
    if (align == 0 || bytesPerSecond == 0)
        return Refuse(out, error, "its format does not add up (it takes no bytes to store)");
    return ReadLayer3(chunks, most, out, error);
}

bool LoadWav(const std::filesystem::path& file, Sound* out, std::string* error, double maxSeconds)
{
    *out = Sound();
    FILE* stream = _wfopen(file.c_str(), L"rb");
    if (stream == nullptr)
        return Refuse(out, error, "cannot open " + file.u8string());
    std::string bytes;
    char part[16384];
    bool tooLarge = false;
    for (size_t got; !tooLarge && (got = std::fread(part, 1, sizeof(part), stream)) > 0;) {
        bytes.append(part, got);
        tooLarge = bytes.size() > kMaxFileSize;
    }
    std::fclose(stream);
    if (tooLarge)
        return Refuse(out, error, file.u8string() + " is too large to be read");
    std::string reason;
    if (!DecodeWav(bytes, out, &reason, maxSeconds))
        return Refuse(out, error, file.filename().u8string() + ": " + reason);
    if (error != nullptr)
        error->clear();
    return true;
}

// --- nicknames --------------------------------------------------------------------------------
std::filesystem::path SoundNames::Find(std::string_view nickname) const
{
    const auto found = files.find(ToLower(nickname));
    return found != files.end() ? found->second : fs::path();
}

double SoundNames::Attenuation(std::string_view nickname) const
{
    const auto found = attenuation.find(ToLower(nickname));
    return found != attenuation.end() ? found->second : 0.0;
}

// An attenuation is taken for decibels. That reading comes from the game's files, not from any
// documentation: the 1,818 values in its lists run from 0 to -25 (speech at 0, clicks around -8,
// background noise lowest), soundcfg.ini puts silence at -96, Freelancer.exe has a warning for a
// value outside 0 to -96, and soundmanager.dll hands Windows a level times 100, where Windows
// takes hundredths of a decibel.
double VolumeFor(double attenuation)
{
    if (!(attenuation < 0.0))  // also when it is not a number
        return 1.0;
    return std::pow(10.0, attenuation / 20.0);
}

void LoadSoundNames(const GameFiles& files, SoundNames* out)
{
    *out = SoundNames();
    IniFile game;
    std::string error;
    if (!LoadIni(files.exeDir / "freelancer.ini", &game, &error)) {
        out->warnings.push_back(error);
        return;
    }
    for (const IniSection& part : game.sections) {
        if (!part.Is("Data"))
            continue;
        for (const IniEntry* entry : part.All("sounds")) {
            if (entry->Str().empty())
                continue;
            const fs::path listFile = InFolder(files.dataDir, entry->Str());
            IniFile list;
            if (!LoadIni(listFile, &list, &error)) {
                out->warnings.push_back(error);
                continue;
            }
            for (const IniSection& section : list.sections) {
                const std::string_view nickname = section.Str("nickname"), file = section.Str("file");
                if (!section.Is("Sound") || nickname.empty())
                    continue;
                if (file.empty()) {
                    out->warnings.push_back(listFile.filename().u8string() + ": the sound " + std::string(nickname) + " names no file");
                    continue;
                }
                const std::string key = ToLower(nickname);
                if (!out->files.emplace(key, InFolder(files.dataDir, file)).second)
                    continue;  // an earlier one has the nickname
                const double attenuation = section.Num("attenuation");
                if (section.Find("attenuation") != nullptr && std::isfinite(attenuation))
                    out->attenuation.emplace(key, attenuation);
            }
        }
    }
}

// --- writing ----------------------------------------------------------------------------------
std::string MakeWav(const Sound& sound, double volume)
{
    std::string out;
    if (sound.rate <= 0 || (sound.channels != 1 && sound.channels != 2))
        return out;
    const double scale = volume > 0.0 ? std::min(volume, 1.0) : 0.0;  // 0 also when it is not a number
    const uint32_t channels = static_cast<uint32_t>(sound.channels), rate = static_cast<uint32_t>(sound.rate);
    const size_t count = sound.samples.size() / channels * channels;
    const uint32_t size = static_cast<uint32_t>(count * sizeof(int16_t));

    out.reserve(44 + size);
    out += "RIFF";
    Append(&out, 36 + size, 4);
    out += "WAVEfmt ";
    Append(&out, 16, 4);
    Append(&out, WAVE_FORMAT_PCM, 2);
    Append(&out, channels, 2);
    Append(&out, rate, 4);
    Append(&out, rate * channels * 2, 4);  // bytes a second
    Append(&out, channels * 2, 2);         // bytes for a sample of every channel
    Append(&out, 16, 2);                   // bits a sample
    out += "data";
    Append(&out, size, 4);
    for (size_t i = 0; i < count; ++i)
        Append(&out, static_cast<uint32_t>(std::lround(sound.samples[i] * scale)), 2);
    return out;
}

}  // namespace fl
